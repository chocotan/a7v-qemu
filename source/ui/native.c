#define _GNU_SOURCE
#include "backend.h"
#include "firmware-abi.h"
#include "abi-generated.h"
#include "worker-queue.h"
#include <dlfcn.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>

static struct a7m5_ui_backend backend;
static struct ui_image gpe={.fd=-1},obj={.fd=-1};
static struct ui_patch patches[9];
static pthread_mutex_t install_lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t progress_changed=PTHREAD_COND_INITIALIZER;
static struct a7m5_ui_progress progress;
static unsigned display_pins;
static int mem_fd=-1,log_fd=2,attached,logged;
static struct a7m5_ui_error attach_error;
static struct ui_image queue_osal={.fd=-1};
static void *queue_osal_handle;
static pthread_t queue_thread,queue_second_thread;
static unsigned queue_second_engine=1;
static int queue_active,dual_engine;
static pid_t queue_owner;
static uint64_t queue_received,queue_freed,queue_applied;
static uintptr_t queue_retained;
static int (*queue_receive)(uint32_t,void **,int32_t),(*queue_release)(uint32_t,void *);
static uint32_t (*queue_size)(void *),(*queue_source)(void *);
static int (*queue_stat)(uint32_t,uint32_t *);
static int (*queue_allocate)(uint32_t,void **,int,int),(*queue_send)(uint32_t,void *);
static void (*queue_set_source)(void *,uint32_t);
static int panel_enabled,panel_published;
static uint64_t queue_draw_tasks,panel_checks;
static uintptr_t panel_retained;
static void log_error(const char *reason)
{
    dprintf(log_fd,"A7M5_UI_REJECT reason=%s\n",reason);
}
static int attach_fail(const char *reason)
{
    attach_error.reason=reason; log_error(reason); return 5;
}
static int physical_map(void *unused,uint64_t address,size_t size,int write,struct a7m5_ui_map *out)
{
    (void)unused;
    if(mem_fd<0 || !a7m5_ui_physical_ok(&backend,address,size)) return 5;
    uint64_t base=address&~4095ULL;
    size_t offset=address-base,length=(offset+size+4095)&~4095UL;
    if(!a7m5_ui_physical_ok(&backend,base,length) || base>INT64_MAX) return 5;
    void *p=mmap(0,length,PROT_READ|(write?PROT_WRITE:0),MAP_SHARED,mem_fd,(off_t)base);
    if(p==MAP_FAILED) return 5;
    *out=(struct a7m5_ui_map){(unsigned char *)p+offset,length-offset,p,length};
    return 0;
}
static int physical_unmap(void *unused,struct a7m5_ui_map *p)
{
    (void)unused;
    int rc=munmap(p->mapping,p->length);
    if(!rc) memset(p,0,sizeof *p);
    return rc?5:0;
}
static int send_draw_comp(void *unused,uint32_t source,const void *status,size_t size)
{
    (void)unused;
    return ((int (*)(uint32_t,const void *,size_t))(gpe.base+UI_GPE_SEND))(source,status,size);
}
static void report_error(void)
{
    if(!backend.initialized || pthread_mutex_lock(&backend.mutex)) return;
    struct a7m5_ui_error e=backend.error;
    int report=e.reason && !logged;
    if(report) logged=1;
    pthread_mutex_unlock(&backend.mutex);
    if(!report) return;
    dprintf(log_fd,"A7M5_UI_REJECT op=%u seq=%u source=%#x item=%u reason=%s bytes=%zu\n",
            e.operation,e.sequence,e.source,e.item,e.reason,e.bytes);
    for(size_t i=0;i<e.bytes;i+=32) {
        char hex[65]; size_t n=e.bytes-i<32?e.bytes-i:32;
        for(size_t j=0;j<n;j++) snprintf(hex+j*2,3,"%02x",e.parameters[i+j]);
        dprintf(log_fd,"A7M5_UI_RAW offset=%#zx hex=%s\n",i,hex);
    }
}
static int set_work_image(unsigned engine,const void *parameters,size_t bytes)
{
    if(bytes!=40 || !parameters || pthread_mutex_lock(&backend.mutex)) return 5;
    uint64_t base,span;
    memcpy(&base,parameters,8); memcpy(&span,(const unsigned char *)parameters+32,8);
    unsigned char *state=(void *)(gpe.base+UI_GPE_WORK_IMAGE_STATE+engine*UI_GPE_WORK_IMAGE_STATE_STRIDE);
    struct a7m5_ui_map memory={0};
    int rc=5;
    if(ui_memory(state,40,PROT_READ|PROT_WRITE) && span<=SIZE_MAX &&
       !physical_map(NULL,base,(size_t)span,0,&memory)) {
        if(!physical_unmap(NULL,&memory) &&
           !((int (*)(unsigned,unsigned,const void *))(gpe.base+UI_GPE_SET_WORK_IMAGE))(engine,0,parameters) &&
           !memcmp(state,parameters,28) && !memcmp(state+32,(const unsigned char *)parameters+32,8)) rc=0;
    }
    if(pthread_mutex_unlock(&backend.mutex)) rc=5;
    dprintf(log_fd,"A7M5_UI_WORK_IMAGE engine=%u base=%#lx bytes=%lu original_setter=1 readback=%u rc=%d virtual=1 physical_ASIC=0\n",
            engine,(unsigned long)base,(unsigned long)span,!rc,rc);
    return rc;
}
static int worker(unsigned op,int gp,int core,uint32_t seq,uint32_t source,const void *p,size_t size)
{
    if(pthread_mutex_lock(&install_lock)) return 5;
    if(!attached || progress.failed || gp<0 || gp>1 || (gp==1 && !dual_engine)) {
        pthread_mutex_unlock(&install_lock); return 5;
    }
    progress.active_workers++;
    pthread_mutex_unlock(&install_lock);
    if(!ui_memory(p,size,PROT_READ)) p=0;
    /* Both explicitly modeled engines use this same serialized software raster. */
    int rc=op==6 ? set_work_image((unsigned)gp,p,size):a7m5_ui_submit(&backend,op,0,core,seq,source,p,size);
    pthread_mutex_lock(&install_lock);
    progress.active_workers--;
    if(rc) progress.failed=1;
    else {
        progress.successful_workers++; progress.engine_workers[gp]++;
        if(op==A7M5_UI_FLUSH) { progress.successful_barriers++; progress.engine_barriers[gp]++; }
    }
    pthread_cond_broadcast(&progress_changed);
    pthread_mutex_unlock(&install_lock);
    if(rc) report_error();
    return rc;
}
static int panel_publish(void)
{
    uint32_t shape[4]={0};
    void *message=NULL;
    unsigned char packet[A7M5_UI_PANEL_PACKET_BYTES];
    int rc;
    if(!panel_enabled || panel_published) return 0;
    if(getpid()!=queue_owner || !queue_draw_tasks || !display_pins) return 5;
    panel_checks++;
    rc=queue_stat(A7M5_UI_PANEL_QUEUE,shape);
    dprintf(log_fd,"A7M5_UI_PANEL_ADMISSION profile=%s check=%lu rc=%d queue=%u/%u/%u/%u virtual=1 not_Sony_data=1\n",
            A7M5_UI_PANEL_PROFILE,(unsigned long)panel_checks,rc,shape[0],shape[1],shape[2],shape[3]);
    if(rc) return 5;
    if(!shape[0] && !shape[1] && !shape[2] && !shape[3]) return 0;
    if(shape[0] || shape[1]!=1 || shape[2] || shape[3]) return 5;
    rc=queue_allocate(A7M5_UI_PANEL_QUEUE,&message,sizeof packet,1);
    if(rc || !message) {
        if(message) panel_retained=(uintptr_t)message;
        dprintf(log_fd,"A7M5_UI_PANEL_ALLOC_FAIL rc=%d retained=%#lx\n",rc,(unsigned long)panel_retained);
        return 5;
    }
    if(queue_size(message)!=sizeof packet || !ui_memory(message,sizeof packet,PROT_READ|PROT_WRITE)) {
        panel_retained=(uintptr_t)message; log_error("virtual-panel-allocation-metadata-or-memory"); return 5;
    }
    rc=a7m5_ui_encode_panel_output(packet,sizeof packet);
    if(!rc) {
        memcpy(message,packet,sizeof packet); queue_set_source(message,A7M5_UI_PANEL_SOURCE);
        rc=queue_size(message)!=sizeof packet || queue_source(message)!=A7M5_UI_PANEL_SOURCE ||
            memcmp(message,packet,sizeof packet) || queue_stat(A7M5_UI_PANEL_QUEUE,shape) ||
            shape[0] || shape[1]!=1 || shape[2] || shape[3];
    }
    if(!rc) rc=queue_send(A7M5_UI_PANEL_QUEUE,message);
    if(rc) {
        int free_rc=queue_release(A7M5_UI_PANEL_QUEUE,message);
        if(free_rc) panel_retained=(uintptr_t)message;
        dprintf(log_fd,"A7M5_UI_PANEL_SEND_FAIL rc=%d free=%d retained=%#lx\n",rc,free_rc,(unsigned long)panel_retained);
        return 5;
    }
    panel_published=1;
    dprintf(log_fd,"A7M5_UI_PANEL_OUTPUT_ENQUEUED source=%#x destination=%#x bytes=%zu output0=640x480 model=%s owner=%ld prior_draws=%lu prior_applied=%lu published=1 virtual=1 not_Sony_data=1 original_LIRO=0 LCD_verified=0\n",
            A7M5_UI_PANEL_SOURCE,A7M5_UI_PANEL_QUEUE,sizeof packet,A7M5_UI_PANEL_PROFILE,(long)queue_owner,
            (unsigned long)queue_draw_tasks,(unsigned long)__atomic_load_n(&queue_applied,__ATOMIC_RELAXED));
    return 0;
}
static void *software_queue(void *engine_pointer)
{
    unsigned engine=engine_pointer ? *(unsigned *)engine_pointer:0;
    uint32_t qid=A7M5_UI_DRAW_QUEUE+engine;
    if(engine>1 || (engine && !dual_engine)) return NULL;
    for(;;) {
        void *message=NULL;
        unsigned char wire[A7M5_UI_DRAW_MAX];
        struct a7m5_ui_draw draw;
        int rc=queue_receive(qid,&message,-1);
        if(rc || !message) {
            if(message) __atomic_store_n(&queue_retained,(uintptr_t)message,__ATOMIC_RELAXED);
            log_error("software-queue-original-receive-failed");
            dprintf(log_fd,"A7M5_UI_QUEUE_RECEIVE_FAIL rc=%d message=%#lx\n",rc,(unsigned long)message);
            break;
        }
        uint64_t received=__atomic_add_fetch(&queue_received,1,__ATOMIC_RELAXED);
        uint32_t bytes=queue_size(message),source=queue_source(message);
        size_t copied=0;
        int valid=getpid()==queue_owner && bytes>=16 && bytes<=sizeof wire &&
            ui_memory(message,bytes,PROT_READ);
        if(valid) {
            memcpy(wire,message,bytes); copied=bytes;
            valid=queue_size(message)==bytes && queue_source(message)==source &&
                !memcmp(message,wire,bytes) &&
                !a7m5_ui_decode_draw(qid,source,wire,bytes,&draw);
        }
        /* The original ReceiveDraw helper also copies and frees before dispatch. */
        rc=queue_release(qid,message);
        if(rc) __atomic_store_n(&queue_retained,(uintptr_t)message,__ATOMIC_RELAXED);
        else __atomic_add_fetch(&queue_freed,1,__ATOMIC_RELAXED);
        if(rc || !valid) {
            log_error(rc?"software-queue-original-free-failed":"software-queue-wire-or-owner-refused");
            dprintf(log_fd,"A7M5_UI_QUEUE_PACKET_FAIL rc=%d valid=%d bytes=%u original_source=%#x copied=%zu\n",
                    rc,valid,bytes,source,copied);
            for(size_t i=0;i<copied;i+=32) {
                char hex[65]; size_t n=copied-i<32?copied-i:32;
                for(size_t j=0;j<n;j++) snprintf(hex+j*2,3,"%02x",wire[i+j]);
                dprintf(log_fd,"A7M5_UI_QUEUE_RAW offset=%#zx hex=%s\n",i,hex);
            }
            break;
        }
        rc=worker(draw.operation,(int)engine,0,draw.sequence,draw.source,draw.parameters,draw.bytes);
        if(!rc) {
            __atomic_add_fetch(&queue_applied,1,__ATOMIC_RELAXED);
            if(!engine && draw.operation!=A7M5_UI_FLUSH && draw.operation!=6) queue_draw_tasks++;
        }
        if(received<=32 || rc)
            dprintf(log_fd,"A7M5_UI_QUEUE_CONSUMED op=%u seq=%u source=%#x bytes=%u received=%lu freed=%lu applied=%lu rc=%d engine=%u virtual_receiver=1 original_LIRO=0\n",
                draw.operation,draw.sequence,draw.source,bytes,(unsigned long)received,
                (unsigned long)__atomic_load_n(&queue_freed,__ATOMIC_RELAXED),
                (unsigned long)__atomic_load_n(&queue_applied,__ATOMIC_RELAXED),rc,engine);
        if(rc) break;
        if(!engine && draw.operation==A7M5_UI_FLUSH && panel_publish()) {
            log_error("virtual-panel-output-publication-failed"); break;
        }
    }
    pthread_mutex_lock(&install_lock); progress.failed=1;
    pthread_cond_broadcast(&progress_changed); pthread_mutex_unlock(&install_lock);
    dprintf(log_fd,"A7M5_UI_QUEUE_STOP received=%lu freed=%lu applied=%lu retained=%#lx failed=1 original_LIRO=0\n",
            (unsigned long)__atomic_load_n(&queue_received,__ATOMIC_RELAXED),
            (unsigned long)__atomic_load_n(&queue_freed,__ATOMIC_RELAXED),
            (unsigned long)__atomic_load_n(&queue_applied,__ATOMIC_RELAXED),
            (unsigned long)__atomic_load_n(&queue_retained,__ATOMIC_RELAXED));
    return NULL;
}
int a7m5_ui_start_queue(const char *profile)
{
    if(!profile || (strcmp(profile,A7M5_UI_QUEUE_PROFILE) && strcmp(profile,A7M5_UI_PANEL_PROFILE) &&
                    strcmp(profile,A7M5_UI_DUAL_PROFILE)) ||
       pthread_mutex_lock(&install_lock)) return 5;
    int rc=5;
    uint32_t shape[4]={0};
    if(!attached || attach_error.reason || !backend.initialized || !display_pins ||
       progress.failed || progress.active_workers || queue_active) goto done;
    errno=0;
    if(!access("/sys/module/liro",F_OK) || errno!=ENOENT) {
        log_error("software-queue-requires-isolated-LIRO-absent-profile"); goto done;
    }
    queue_osal_handle=dlopen("/usr/lib/libosal_uipc.so",RTLD_NOW|RTLD_NOLOAD);
    if(!queue_osal_handle || ui_image_open(queue_osal_handle,2,&queue_osal)) goto clean;
    queue_receive=(void *)(queue_osal.base+UI_OSAL_RECEIVE);
    queue_release=(void *)(queue_osal.base+UI_OSAL_RELEASE);
    queue_size=(void *)(queue_osal.base+UI_OSAL_MESSAGE_SIZE);
    queue_source=(void *)(queue_osal.base+UI_OSAL_MESSAGE_SOURCE);
    queue_stat=(void *)(queue_osal.base+UI_OSAL_QUEUE_STAT);
    queue_allocate=(void *)(queue_osal.base+UI_OSAL_ALLOCATE);
    queue_set_source=(void *)(queue_osal.base+UI_OSAL_SET_SOURCE);
    queue_send=(void *)(queue_osal.base+UI_OSAL_SEND);
    int status=queue_stat(A7M5_UI_DRAW_QUEUE,shape);
    if(status || shape[0] || shape[1] || shape[2] || shape[3]) {
        log_error("software-queue-not-empty-or-already-consumed");
        dprintf(log_fd,"A7M5_UI_QUEUE_ADMISSION_FAIL rc=%d queued=%u consumers=%u broadcast=%u sync=%u\n",
                status,shape[0],shape[1],shape[2],shape[3]); goto clean;
    }
    dual_engine=!strcmp(profile,A7M5_UI_DUAL_PROFILE);
    if(dual_engine) {
        memset(shape,0,sizeof shape);
        if(queue_stat(A7M5_UI_DRAW_QUEUE+1,shape) || shape[0] || shape[1] || shape[2] || shape[3]) {
            log_error("software-GPE1-queue-not-empty-or-already-consumed"); goto clean;
        }
    }
    panel_enabled=!strcmp(profile,A7M5_UI_PANEL_PROFILE) || dual_engine;
    panel_published=0; panel_checks=0; panel_retained=0; queue_draw_tasks=0;
    queue_owner=getpid(); queue_active=1;
    rc=pthread_create(&queue_thread,NULL,software_queue,NULL);
    if(rc) { queue_active=0; rc=5; goto clean; }
    if(dual_engine) {
        rc=pthread_create(&queue_second_thread,NULL,software_queue,&queue_second_engine);
        if(rc) {
            progress.failed=1; pthread_cond_broadcast(&progress_changed);
            log_error("software-GPE1-thread-create-failed-resident-state-retained"); rc=5; goto done;
        }
    }
    dprintf(log_fd,"A7M5_UI_QUEUE_STARTED profile=%s qid=%#x owner=%ld process_lifetime=1 virtual_receiver=1 original_LIRO=0 pixels_verified=0\n",
            profile,A7M5_UI_DRAW_QUEUE,(long)queue_owner);
    rc=0; goto done;
clean:
    ui_image_close(&queue_osal);
    if(queue_osal_handle) dlclose(queue_osal_handle);
    queue_osal_handle=NULL;
done:
    pthread_mutex_unlock(&install_lock); return rc;
}
#define WORKER(name,op,size) static int name(int gp,int core,uint32_t seq,uint32_t source,const void *p) \
    { return worker(op,gp,core,seq,source,p,size); }
WORKER(fill,A7M5_UI_FILL,0x38)
WORKER(blit,A7M5_UI_BLIT,0x90)
WORKER(stretch,A7M5_UI_STRETCH,0x90)
WORKER(frames,A7M5_UI_FRAMES,0xf0)
WORKER(flush,A7M5_UI_FLUSH,0x18)
WORKER(multi,A7M5_UI_MULTI,0x318)
static int draw_initialize(int gp)
{
    if(!gp && attached && backend.initialized && mem_fd>=0 && !backend.error.reason) return 0;
    dprintf(log_fd,"A7M5_UI_REJECT reason=software-init-state-or-engine gpe=%d\n",gp);
    return 5;
}
static int gperm_initialize(const void *object)
{
    int gp;
    if(!ui_memory(object,12,PROT_READ)) { log_error("gperm-init-object-unreadable"); return 5; }
    memcpy(&gp,(const char *)object+8,4);
    return draw_initialize(gp);
}
static uint64_t u64(const void *p) { uint64_t x; memcpy(&x,p,8); return x; }
static int original_image_functions(void *image,uintptr_t *table)
{
    if(!ui_memory(image,8,PROT_READ)) return 0;
    *table=u64(image);
    if(*table<obj.base || *table-obj.base>obj.bytes || !ui_memory((void *)*table,0x60,PROT_READ)) return 0;
    for(size_t offset=0x48;offset<=0x58;offset+=8) {
        uintptr_t fn=u64((void *)(*table+offset));
        if(fn<obj.base || fn-obj.base>=obj.spec->executable_bytes || !ui_memory((void *)fn,4,PROT_EXEC)) return 0;
    }
    return 1;
}
struct image_lock { void *image; uintptr_t table; };
static int image_lock(void *opaque,struct a7m5_lz_image *out)
{
    struct image_lock *l=opaque;
    out->bits=((void *(*)(void *,unsigned *))(obj.base+UI_OBJ_WRITE_LOCK))(l->image,&out->stride);
    ((void (*)(void *,uint16_t *,uint16_t *))u64((void *)(l->table+0x58)))(l->image,&out->width,&out->height);
    out->capacity=(size_t)out->stride*out->height;
    if(!out->capacity || out->capacity>A7M5_UI_MAX_SPAN || !ui_memory(out->bits,out->capacity,PROT_READ|PROT_WRITE))
        out->bits=0;
    return 0; /* the original lock call must always be paired, even on invalid returned bits */
}
static int image_unlock(void *opaque)
{
    struct image_lock *l=opaque;
    ((void (*)(void *))(obj.base+UI_OBJ_WRITE_UNLOCK))(l->image);
    return 0;
}
static unsigned long lz_decode(void *object)
{
    unsigned char p[0x24];
    const char *reason="lz-original-object-or-stream-identity";
    if(backend.error.reason) return 0;
    if(!attached || !ui_memory(object,sizeof p,PROT_READ)) goto bad;
    memcpy(p,object,sizeof p);
    void *stream=(void *)u64(p+8),*image=(void *)u64(p+16);
    if(!ui_memory(stream,0x20,PROT_READ) || u64(stream)!=obj.base+UI_OBJ_MEMORY_STREAM_VPTR ||
       u64((void *)(obj.base+UI_OBJ_MEMORY_STREAM_VPTR+0x58))!=obj.base+UI_OBJ_MEMORY_STREAM_GETTER) goto bad;
    struct a7m5_lz_view v={.input=(const void *)u64((const char *)stream+16),.input_capacity=u64((const char *)stream+24)};
    uint32_t input_size;
    memcpy(&v.format,p+24,4); memcpy(&v.width,p+28,2); memcpy(&v.height,p+30,2); memcpy(&input_size,p+32,4);
    v.input_size=input_size;
    struct image_lock l={image,0};
    if(v.input_size>v.input_capacity || !ui_memory(v.input,v.input_size,PROT_READ) || !original_image_functions(image,&l.table)) goto bad;
    struct a7m5_lz_io io={&l,image_lock,image_unlock};
    if(!a7m5_ui_lz_decode(&v,&io,&reason)) return 1;
bad:
    if(backend.initialized && !pthread_mutex_lock(&backend.mutex)) {
        if(!backend.error.reason) {
            backend.error=(struct a7m5_ui_error){.operation=0x77,.reason=reason};
            if(ui_memory(object,sizeof p,PROT_READ)) {
                backend.error.bytes=sizeof p; memcpy(backend.error.parameters,object,sizeof p);
            }
        }
        pthread_mutex_unlock(&backend.mutex);
    }
    report_error(); return 0;
}
int a7m5_ui_display_retain(void)
{
    if(pthread_mutex_lock(&install_lock)) return 5;
    int rc=(!attached || attach_error.reason || !backend.initialized || progress.failed)?5:0;
    if(!rc) display_pins++;
    pthread_mutex_unlock(&install_lock); return rc;
}
int a7m5_ui_display_release(void)
{
    if(pthread_mutex_lock(&install_lock)) return 5;
    int rc=display_pins?0:5;
    if(!rc) display_pins--;
    pthread_mutex_unlock(&install_lock); return rc;
}
int a7m5_ui_progress_wait(struct a7m5_ui_progress *out,unsigned ms)
{
    if(!out || ms>1000 || pthread_mutex_lock(&install_lock)) return 5;
    int rc=0; struct timespec until;
    if(clock_gettime(CLOCK_REALTIME,&until)) rc=5;
    else { until.tv_sec+=ms/1000; until.tv_nsec+=(long)(ms%1000)*1000000;
        if(until.tv_nsec>=1000000000) { until.tv_sec++; until.tv_nsec-=1000000000; } }
    while(!rc && attached && progress.active_workers) {
        if(!ms) { rc=5; break; }
        int e=pthread_cond_timedwait(&progress_changed,&install_lock,&until);
        if(e) rc=5;
    }
    if(!attached || !backend.initialized || progress.failed) rc=5;
    if(!rc && pthread_mutex_lock(&backend.mutex)) rc=5;
    else if(!rc) { if(backend.error.reason) rc=5; pthread_mutex_unlock(&backend.mutex); }
    *out=progress;
    pthread_mutex_unlock(&install_lock); return rc;
}
int a7m5_ui_raster_trylock(void)
{
    if(pthread_mutex_lock(&install_lock)) return 5;
    int rc=(!attached || !display_pins || progress.failed || progress.active_workers ||
            !backend.initialized || pthread_mutex_trylock(&backend.mutex))?5:0;
    if(!rc && backend.error.reason) { pthread_mutex_unlock(&backend.mutex); rc=5; }
    pthread_mutex_unlock(&install_lock); return rc;
}
int a7m5_ui_raster_unlock(void) { return pthread_mutex_unlock(&backend.mutex)?5:0; }
const struct a7m5_ui_error *a7m5_ui_last_error(void)
{
    return backend.error.reason?&backend.error:&attach_error;
}
static void release_resources(void)
{
    if(backend.initialized) a7m5_ui_backend_destroy(&backend);
    if(mem_fd>=0) close(mem_fd);
    mem_fd=-1; ui_image_close(&obj); ui_image_close(&gpe);
}
int a7m5_ui_install(const struct a7m5_ui_profile *profile,void *gpe_handle,void *obj_handle)
{
    if(pthread_mutex_lock(&install_lock)) return 5;
    int rc=5;
    if(attached || !profile) { attach_fail("attach-state-or-profile"); goto done; }
    memset(&attach_error,0,sizeof attach_error); memset(&progress,0,sizeof progress); logged=0;
    log_fd=profile->log_fd>=0?profile->log_fd:2;
    if(ui_image_open(gpe_handle,0,&gpe) || ui_image_open(obj_handle,1,&obj)) {
        attach_fail("whole-ELF-mapped-bytes-anchor-or-relocated-slot"); goto clean;
    }
    struct a7m5_ui_io io={0,physical_map,physical_unmap,send_draw_comp};
    if(a7m5_ui_backend_init(&backend,profile,&io)) { attach_fail("explicit-RAM-DMM-profile"); goto clean; }
    for(size_t i=0;i<backend.callback_count;i++)
        if(!ui_memory((void *)backend.callbacks[i],4,PROT_EXEC)) { attach_fail("callback-not-executable"); goto clean; }
    mem_fd=open("/dev/mem",O_RDWR|O_SYNC|O_CLOEXEC);
    if(mem_fd<0) { attach_fail("physical-memory-open"); goto clean; }
    for(size_t i=0;i<backend.dmm_count;i++) {
        struct a7m5_ui_map m={0};
        if(physical_map(0,backend.dmm[i].begin,4096,0,&m) || physical_unmap(0,&m)) {
            attach_fail("explicit-DMM-first-page-map-probe"); goto clean;
        }
    }
    uintptr_t replacements[9]={(uintptr_t)draw_initialize,(uintptr_t)gperm_initialize,(uintptr_t)fill,
        (uintptr_t)blit,(uintptr_t)stretch,(uintptr_t)frames,(uintptr_t)flush,(uintptr_t)multi,(uintptr_t)lz_decode};
    for(size_t i=0;i<8;i++) patches[i]=(struct ui_patch){(uintptr_t *)(gpe.base+gpe_slots[i].va),gpe.base+gpe_slots[i].original,replacements[i]};
    patches[8]=(struct ui_patch){(uintptr_t *)(obj.base+obj_slots[0].va),obj.base+obj_slots[0].original,replacements[8]};
    rc=ui_patch_words(patches,9,0);
    if(rc==5) { attach_fail("attach-pages-or-original-slot-changed"); goto clean; }
    attached=1;
    if(rc==6) { attach_error.reason="page-protection-recovery-required-retain-DSO"; log_error(attach_error.reason); }
    else dprintf(log_fd,"A7M5_UI_ATTACHED gpe_slots=8 lz_slot=1 physical_payload=mmap_SHARED original_PNG=retained\n");
    goto done;
clean:
    release_resources(); rc=5;
done:
    pthread_mutex_unlock(&install_lock); return rc;
}
int a7m5_ui_uninstall(void)
{
    if(pthread_mutex_lock(&install_lock)) return 5;
    int rc=attached && !queue_active && !display_pins && !progress.active_workers?ui_patch_words(patches,9,1):5;
    if(!rc) { attached=0; release_resources(); }
    else log_error("detach-rejected-retain-DSO-and-original-handles");
    pthread_mutex_unlock(&install_lock); return rc;
}
