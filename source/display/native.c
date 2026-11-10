#define _GNU_SOURCE
#include "internal.h"
#include "abi.h"
#include "mp-frame.h"
#include "../ui/worker-queue.h"
#include "display-abi-generated.h"
#include <dlfcn.h>
#include <fcntl.h>
#include <link.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static pthread_mutex_t lifecycle=PTHREAD_MUTEX_INITIALIZER;
static struct display_core core;
static struct display_code code;
static struct ui_image obj={.fd=-1},df={.fd=-1},osal={.fd=-1};
static void *held_obj,*held_df,*held_osal;
static int attached,ui_pin,mem_fd=-1,log_fd=2;
static enum a7m5_display_mode mode;
static int (*native_send)(uint32_t,void *),(*native_free)(uint32_t,void *);
static uint32_t (*native_source)(void *),(*native_size)(void *);
static struct fc_native bitmap_api;
struct arrival { struct display_ticket *ticket; uintptr_t dataflow; uint32_t source,queue,bytes; unsigned char body[40]; };
static __thread struct { struct display_ticket *pending; struct arrival arrival; int preparing,finish_seen,finish_rc; } local;
extern void display_processor_veneer(void),display_free_veneer(void);
static void rejected(const char *why)
{
    display_fault(&core,why); dprintf(log_fd,"A7M5_DISPLAY_REJECT reason=%s\n",why);
}
static int readable(const void *p,size_t n) { return ui_memory(p,n,PROT_READ); }
static void *select_bitmap(void *proxy)
{
    if(!readable(proxy,0x58)) return 0;
    void *p=((void *(*)(void *))(obj.base+FC_PROXY_SELECT))(proxy);
    return ui_memory(p,0xb8,PROT_READ|PROT_WRITE)?p:0;
}
static int allocated_rect(void *b,const struct fc_rect **r)
{
    int rc=((int (*)(void *,const struct fc_rect **))(obj.base+FC_ALLOCATED_RECT))(b,r);
    return rc || !readable(*r,sizeof **r)?5:0;
}
static int physical_map(void *unused,uint64_t address,size_t n,int write,struct a7m5_ui_map *out)
{
    (void)unused;
    if(mem_fd<0 || !n || address<core.lcd.begin || address>=core.lcd.end || n>core.lcd.end-address) return 5;
    uint64_t base=address&~4095ULL; size_t offset=(size_t)(address-base),length=(offset+n+4095)&~4095UL;
    if(base>INT64_MAX || length>core.lcd.end-base) return 5;
    void *p=mmap(0,length,PROT_READ|(write?PROT_WRITE:0),MAP_SHARED,mem_fd,(off_t)base);
    if(p==MAP_FAILED) return 5;
    *out=(struct a7m5_ui_map){(unsigned char *)p+offset,length-offset,p,length}; return 0;
}
static int physical_unmap(void *unused,struct a7m5_ui_map *m)
{
    (void)unused;
    if(munmap(m->mapping,m->length)) return 5;
    memset(m,0,sizeof *m); return 0;
}
static int original_dataflow_import(uintptr_t actual,uintptr_t resolved,uintptr_t base)
{
    return actual==resolved || actual==base+DISPLAY_DF_LAZY_PLT;
}
static uintptr_t word(uintptr_t address) { uintptr_t v; memcpy(&v,(void *)address,8); return v; }
static int completion(void *unused,uintptr_t owner,uint64_t epoch)
{
    (void)unused;
    if(!readable((void *)(obj.base+0x330748),16) || word(obj.base+0x330748)!=obj.base+0x103228 ||
       word(obj.base+0x330750)!=owner) return 5;
    ((void (*)(void))(obj.base+0x107fe4))(); /* only the VDT semaphore; no unacquired InternalCmd semaphore */
    dprintf(log_fd,"A7M5_DISPLAY_COMPLETED epoch=%lu owner=%#lx\n",(unsigned long)epoch,(unsigned long)owner);
    return 0;
}
uint32_t display_native_prepare(void *owner,struct fc_update *record)
{
    struct a7m5_ui_progress before={0},after={0};
    int eligible=attached && !local.preparing && !local.pending && !a7m5_ui_progress_wait(&before,1000);
    if(!eligible) rejected("producer-reentry-pending-or-GPE-before-barrier");
    int prior_preparing=local.preparing;
    if(eligible) { local.preparing=1; local.finish_seen=0; local.finish_rc=5; }
    uint32_t original=((uint32_t (*)(void *,struct fc_update *))(obj.base+FC_PROXY_PREPARE))(owner,record);
    if(eligible) local.preparing=prior_preparing;
    if(!eligible || !(original&255)) return original;
    if(local.finish_seen!=1 || local.finish_rc || a7m5_ui_progress_wait(&after,1000) ||
       after.successful_barriers<=before.successful_barriers || after.successful_workers<=before.successful_workers ||
       !readable(record,sizeof *record)) { rejected("original-DrawFinish-or-successful-software-barrier"); return original; }
    void *bitmap=select_bitmap(owner); uint64_t bytes=0;
    if(!bitmap || bitmap_api.size(bitmap,&bytes) || !bytes || bytes>core.slot_bytes) { rejected("proxy-copy-capacity"); return original; }
    unsigned char *pixels=malloc((size_t)bytes); struct fc_pixels frame;
    if(!pixels || fc_copy_proxy(&bitmap_api,owner,record,pixels,(size_t)bytes,&frame)) {
        free(pixels); rejected("proxy-native-reference-read-lease-or-copy"); return original;
    }
    if(mode==A7M5_DISPLAY_OBSERVER) {
        if(display_observe(&core,(uintptr_t)owner,record,&frame,pixels)) rejected("observer-LCD-readback");
    } else {
        local.pending=display_prepare(&core,(uintptr_t)owner,record,&frame,pixels);
        if(!local.pending) free(pixels);
    }
    return original; /* preserve original bool bits on every branch */
}
int display_native_finish(void)
{
    int rc=((int (*)(void))(obj.base+0x1107a8))();
    if(local.preparing) { local.finish_seen++; local.finish_rc=rc; }
    return rc;
}
int display_native_send(uint32_t destination,void *message)
{
    struct display_ticket *t=0;
    /* Original allocation is still owned here; never dereference it after native_send. */
    if(message && readable(message,1) && *(unsigned char *)message==1 && (local.pending || destination==DISPLAY_QUEUE)) {
        size_t bytes=native_size(message);
        t=local.pending; local.pending=0;
        if(!t || bytes!=40 || !readable(message,40) ||
           display_bind(&core,t,(uintptr_t)message,destination,native_source(message),message,bytes)) {
            if(t) display_drop(&core,t);
            t=0; rejected("internal-send-without-matching-producer-ticket");
        }
    }
    int rc=native_send(destination,message); /* unmodified two-argument OSAL ABI and original wire */
    if(t) display_sent(&core,t,rc);
    return rc;
}
int display_native_receiver_free(uint32_t queue,void *message,void *dataflow)
{
    struct display_ticket *t=0;
    if(local.arrival.dataflow) { rejected("receiver-handoff-not-consumed"); display_drop(&core,local.arrival.ticket); memset(&local.arrival,0,sizeof local.arrival); }
    if(queue==DISPLAY_QUEUE && message && readable(dataflow,0x198) && word((uintptr_t)dataflow)==df.base+DISPLAY_MSG_VPTR) {
        uint32_t type,size,source; memcpy(&type,(char *)dataflow+8,4); memcpy(&source,(char *)dataflow+16,4);
        uint16_t copied; memcpy(&copied,(char *)dataflow+12,2);
        size=native_size(message);
        if(type==2 && source==DISPLAY_QUEUE && source==native_source(message) && copied==size &&
           ((size==40 && readable(message,40) && *(unsigned char *)message==1) ||
            (size==16 && readable(message,16) && *(unsigned char *)message==2)) &&
           !memcmp((char *)dataflow+24,message,size)) {
            struct arrival *a=&local.arrival;
            a->dataflow=(uintptr_t)dataflow; a->queue=queue; a->source=source; a->bytes=size;
            memcpy(a->body,message,size);
            if(size==40) a->ticket=t=display_transfer(&core,(uintptr_t)message,(uintptr_t)dataflow,queue,source,a->body,size);
        }
    }
    if(!t && message) {
        /* A known bound allocation may be freed on a rejected branch. Remove its
         * private map reference before the real free, never leave a stale pointer binding. */
        struct display_ticket *invalid=display_transfer(&core,(uintptr_t)message,0,queue,0,0,0);
        if(invalid) { rejected("invalid-receiver-proof"); display_drop(&core,invalid); }
    }
    int rc=native_free(queue,message); /* original receiver owns/free; no shadow free */
    if(t) display_receiver_freed(&core,t,rc);
    else if(rc && local.arrival.dataflow) rejected("original-command2-free-failed");
    return rc;
}
void display_native_processor(void *processor,const void *body,uint32_t source,void *dataflow)
{
    struct arrival a=local.arrival; memset(&local.arrival,0,sizeof local.arrival);
    unsigned command=readable(body,1)?*(const unsigned char *)body:0;
    if(command==1) {
        uintptr_t cb=0,owner=0;
        if(readable((char *)processor+0x20,8)) cb=word((uintptr_t)processor+0x20);
        if(readable((void *)(obj.base+0x330750),8)) owner=word(obj.base+0x330750);
        if(!readable(body,40) || a.dataflow!=(uintptr_t)dataflow || a.bytes!=40 || source!=a.source ||
           memcmp(body,a.body,40)) rejected("processor-native-identity-or-body");
        else (void)display_consume(&core,a.ticket,(uintptr_t)dataflow,(uintptr_t)processor,cb,owner,source,body,40);
    } else {
        ((void (*)(void *,const void *,uint32_t))(obj.base+0x1054a0))(processor,body,source);
        if(command==2) {
            if(!readable(body,16) || a.dataflow!=(uintptr_t)dataflow || a.bytes!=16 || source!=DISPLAY_QUEUE ||
               memcmp(body,a.body,16) || !readable((char *)processor+0x20,8)) rejected("command2-native-message-identity");
            else (void)display_register(&core,(uintptr_t)processor,word((uintptr_t)processor+0x20),obj.base+0x107fe4);
        }
    }
    display_drop(&core,a.ticket);
}
void a7m5_display_thread_leave(void)
{
    if(local.pending || local.arrival.ticket) {
        rejected("thread-left-with-unretired-private-ticket");
        display_drop(&core,local.pending); display_drop(&core,local.arrival.ticket);
    }
    memset(&local,0,sizeof local);
}
int a7m5_display_get_stats(struct a7m5_display_stats *out)
{
    if(!out || !core.initialized) return 5;
    pthread_mutex_lock(&core.mutex); *out=core.stats; pthread_mutex_unlock(&core.mutex); return 0;
}
static void *hold(void *handle)
{
    struct link_map *lm=0;
    if(!handle || dlinfo(handle,RTLD_DI_LINKMAP,&lm) || !lm) return 0;
    return dlopen(lm->l_name,RTLD_NOW|RTLD_NOLOAD);
}
static int cleanup(void)
{
    if(code.live) return 6; /* original handles own any borrowed loader reservation */
    if(core.initialized) { int rc=display_core_destroy(&core); if(rc) return rc; }
    if(mem_fd>=0) { if(close(mem_fd)) return 6; mem_fd=-1; }
    display_image_close(&osal); display_image_close(&df); display_image_close(&obj);
    if(held_osal) { if(dlclose(held_osal)) return 6; held_osal=0; }
    if(held_df) { if(dlclose(held_df)) return 6; held_df=0; }
    if(held_obj) { if(dlclose(held_obj)) return 6; held_obj=0; }
    if(ui_pin) { if(a7m5_ui_display_release()) return 6; ui_pin=0; }
    return 0;
}
int a7m5_display_install(const struct a7m5_display_profile *p,void *obj_handle,void *df_handle)
{
    pthread_mutex_lock(&lifecycle); int rc=5;
    const char *stage="state-or-profile";
    if(attached || !p) goto done;
    log_fd=p->log_fd>=0?p->log_fd:2;
    stage="GPE-lifecycle-pin";
    if(a7m5_ui_display_retain()) goto done;
    ui_pin=1;
    stage="retain-original-handles";
    held_obj=hold(obj_handle); held_df=hold(df_handle);
    stage="original-libObj-image";
    if(display_image_open(held_obj,&display_spec_0,&obj)) goto fail;
    stage="original-dataflow-image";
    if(display_image_open(held_df,&display_spec_1,&df)) goto fail;
    Dl_info info;
    stage="original-OSAL-image";
    if(!dladdr(dlsym(held_obj,"osal_snd_msg"),&info) || !info.dli_fname ||
       !(held_osal=dlopen(info.dli_fname,RTLD_NOW|RTLD_NOLOAD)) || display_image_open(held_osal,&display_spec_2,&osal)) goto fail;
    native_send=(void *)(osal.base+DISPLAY_OSAL_SND_MSG); native_free=(void *)(osal.base+DISPLAY_OSAL_FREE_MSG);
    native_source=(void *)(osal.base+DISPLAY_OSAL_GET_MSG_SRC); native_size=(void *)(osal.base+DISPLAY_OSAL_MSG_SIZE);
    stage="original-OSAL-GOT";
    if(word(obj.base+0x2c5698)!=(uintptr_t)native_send ||
       !original_dataflow_import(word(df.base+0x5a540),(uintptr_t)native_free,df.base) ||
       word(obj.base+0x2c5858)!=(uintptr_t)native_source ||
       !original_dataflow_import(word(df.base+0x5a108),(uintptr_t)native_size,df.base)) {
        dprintf(log_fd,"A7M5_DISPLAY_GOT send=%#lx/%#lx free=%#lx/%#lx source=%#lx/%#lx size=%#lx/%#lx obj=%#lx df=%#lx osal=%#lx\n",
            (unsigned long)word(obj.base+0x2c5698),(unsigned long)(uintptr_t)native_send,
            (unsigned long)word(df.base+0x5a540),(unsigned long)(uintptr_t)native_free,
            (unsigned long)word(obj.base+0x2c5858),(unsigned long)(uintptr_t)native_source,
            (unsigned long)word(df.base+0x5a108),(unsigned long)(uintptr_t)native_size,
            (unsigned long)obj.base,(unsigned long)df.base,(unsigned long)osal.base);
        goto fail;
    }
    struct display_io io={0,physical_map,physical_unmap,completion};
    stage="exclusive-LCD-profile";
    if(display_core_init(&core,p,&io)) goto fail;
    mode=p->mode;
    bitmap_api=(struct fc_native){.libobj_base=obj.base,.select_bitmap=select_bitmap,
        .addref=(void *)(obj.base+FC_ADDREF),.release=(void *)(obj.base+FC_RELEASE),
        .read_lock=(void *)(obj.base+FC_READ_LOCK),.read_unlock=(void *)(obj.base+FC_READ_UNLOCK),
        .allocated_rect=allocated_rect,.physical=(void *)(obj.base+FC_PHYSICAL),
        .row_pixels=(void *)(obj.base+FC_ROW_PIXELS),.size=(void *)(obj.base+FC_SIZE),.format=(void *)(obj.base+FC_FORMAT),
        .readable=readable,.try_raster=a7m5_ui_raster_trylock,.unlock_raster=a7m5_ui_raster_unlock};
    stage="open-physical-RAM";
    mem_fd=open("/dev/mem",O_RDWR|O_SYNC|O_CLOEXEC);
    if(mem_fd<0) goto fail;
    uintptr_t sites[]={obj.base+0x102c80,obj.base+0x102fe4,obj.base+0x10182c,obj.base+0x107f08,obj.base+0x1050c8,df.base+0x35410};
    uintptr_t targets[]={(uintptr_t)display_native_prepare,(uintptr_t)display_native_prepare,(uintptr_t)display_native_finish,
        (uintptr_t)display_native_send,(uintptr_t)display_processor_veneer,(uintptr_t)display_free_veneer};
    uint32_t original[]={0x97fffb71,0x97fffa98,0x97fd623d,0x97fd444a,0x940000f6,0x97fff23c};
    struct display_borrow borrow={&obj,&df,DISPLAY_OBJ_PADDING_BEGIN,DISPLAY_OBJ_PADDING_END};
    stage="native-callsite-patches";
    rc=display_code_install(&code,sites,original,targets,mode==A7M5_DISPLAY_OBSERVER?3:6,&borrow);
    if(rc==5) goto fail;
    attached=1;
    dprintf(log_fd,"A7M5_DISPLAY_ATTACHED mode=%u lcd=%#lx..%#lx rc=%d guest_pixels_verified=0\n",mode,(unsigned long)p->lcd.begin,(unsigned long)p->lcd.end,rc);
    goto done;
 fail:
    { int clean=cleanup(); rc=clean?6:5; if(clean) attached=1; }
 done:
    if(rc) dprintf(log_fd,"A7M5_DISPLAY_ATTACH_REJECT stage=%s rc=%d\n",stage,rc);
    pthread_mutex_unlock(&lifecycle); return rc;
}
#include "mp-native.inc"

int a7m5_display_uninstall(void)
{
    pthread_mutex_lock(&lifecycle); int rc=5;
    if(!attached || mp_active || core.stats.outstanding) goto done;
    if(code.live) { rc=display_code_restore(&code); if(rc) goto done; }
    rc=cleanup(); if(!rc) attached=0;
 done:
    pthread_mutex_unlock(&lifecycle); return rc;
}
