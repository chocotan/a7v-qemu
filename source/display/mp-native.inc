/* Included in native.c: shares its verified original libraries and exclusive LCD core. */
static pthread_t mp_thread;
static int mp_active;
static pid_t mp_owner;
static uintptr_t mp_retained;
static uint64_t mp_frames;
static int (*mp_receive)(uint32_t,void **,int32_t),(*mp_stat)(uint32_t,uint32_t *);
static int (*mp_allocate)(uint32_t,void **,int,int);
static void (*mp_set_source)(void *,uint32_t);
static int mp_original_resources(struct mp_frame_resource resources[2])
{
    uintptr_t frame=obj.base+0x331330;
    for(unsigned i=0;i<2;i++) {
        uintptr_t space=frame+0x1098+i*0x38,bitmap=frame+0x1178+i*0x30;
        if(!readable((void *)space,0x28) || !readable((void *)bitmap,0x30)) return 5;
        resources[i].owner=space; resources[i].bitmap=bitmap;
        memcpy(resources[i].space,(void *)space,0x28);
        memcpy(resources[i].descriptor,(void *)bitmap,0x30);
    }
    return 0;
}
static int mp_source_allowed(uint64_t address,size_t bytes)
{
    int ram=0,dmm=0;
    if(!bytes || address>UINT64_MAX-bytes || bytes>core.slot_bytes) return 0;
    for(size_t i=0;i<core.ram_count;i++)
        if(address>=core.ram[i].begin && address<core.ram[i].end && bytes<=core.ram[i].end-address) ram=1;
    for(size_t i=0;i<core.dmm_count;i++)
        if(address>=core.dmm[i].begin && address<core.dmm[i].end && bytes<=core.dmm[i].end-address) dmm=1;
    return ram && dmm;
}
static int mp_copy_pixels(const struct fc_pixels *frame,unsigned char *pixels)
{
    uint64_t base=frame->physical&~4095ULL;
    size_t offset=(size_t)(frame->physical-base),length=(offset+frame->bytes+4095)&~4095UL;
    if(!mp_source_allowed(base,length) || base>INT64_MAX) return 5;
    void *first=mmap(NULL,length,PROT_READ,MAP_SHARED,mem_fd,(off_t)base);
    if(first==MAP_FAILED) return 5;
    memcpy(pixels,(unsigned char *)first+offset,(size_t)frame->bytes);
    void *second=mmap(NULL,length,PROT_READ,MAP_SHARED,mem_fd,(off_t)base);
    int rc=second==MAP_FAILED ? 5:memcmp(pixels,(unsigned char *)second+offset,(size_t)frame->bytes) ? 5:0;
    if(second!=MAP_FAILED && munmap(second,length)) rc=5;
    if(munmap(first,length)) rc=5;
    return rc;
}
static int mp_wait_raster(struct a7m5_ui_progress *progress,uint32_t shape[4],const char **stage)
{
    for(unsigned attempt=0;attempt<1000;attempt++) {
        *stage="GPE-work-progress";
        int rc=a7m5_ui_progress_wait(progress,0);
        if(progress->failed) return 5;
        if(!rc && progress->engine_workers[1]>=2 && progress->engine_barriers[1]) {
            *stage="GPE-queue-shape";
            if(mp_stat(A7M5_UI_DRAW_QUEUE+1,shape) || shape[1]>1 || shape[2] || shape[3]) return 5;
            if(!shape[0] && shape[1]==1) {
                *stage="raster-lock";
                if(!a7m5_ui_raster_trylock()) {
                    *stage="locked-GPE-queue-shape";
                    if(mp_stat(A7M5_UI_DRAW_QUEUE+1,shape) || shape[1]>1 || shape[2] || shape[3]) {
                        a7m5_ui_raster_unlock();return 5;
                    }
                    if(!shape[0] && shape[1]==1) return 0;
                    if(a7m5_ui_raster_unlock()) return 5;
                }
            }
        }
        usleep(1000);
    }
    return 5;
}
static int mp_process(void *message)
{
    unsigned char wire[MP_FRAME_BYTES];
    struct mp_frame_resource resources[2],again[2];
    struct mp_frame_plan plan;
    struct a7m5_ui_progress progress={0};
    unsigned char *pixels=NULL;
    void *reply=NULL;
    uint32_t shape[4]={0};
    int rc=5,locked=0,copied=0;
    const char *stage="request-metadata";
    if(getpid()!=mp_owner || !message || native_size(message)!=sizeof wire ||
       native_source(message)!=MP_FRAME_SOURCE || !readable(message,sizeof wire)) goto done;
    memcpy(wire,message,sizeof wire);copied=1;stage="request-resource-decode";
    if(native_size(message)!=sizeof wire || native_source(message)!=MP_FRAME_SOURCE ||
       memcmp(wire,message,sizeof wire) || mp_original_resources(resources) || mp_original_resources(again) ||
       memcmp(resources,again,sizeof resources) ||
       mp_frame_decode(MP_FRAME_QUEUE,MP_FRAME_SOURCE,wire,sizeof wire,resources,2,&plan)) goto done;
    if(mp_wait_raster(&progress,shape,&stage)) goto done;
    locked=1;stage="pixel-copy-resource-readback";
    pixels=malloc((size_t)plan.pixels.bytes);
    if(!pixels || mp_copy_pixels(&plan.pixels,pixels) || mp_original_resources(again) ||
       memcmp(resources,again,sizeof resources) || memcmp(wire,message,sizeof wire)) goto done;
    stage="raster-unlock";
    if(a7m5_ui_raster_unlock()) { locked=0; goto done; }
    locked=0;stage="request-free";
    if(native_free(MP_FRAME_QUEUE,message)) goto retained;
    message=NULL;stage="LCD-publish";
    if(mp_frames==UINT64_MAX || display_publish(&core,mp_frames+1,&plan.pixels,pixels)) goto done;
    stage="completion-queue-shape";
    if(mp_stat(MP_FRAME_SOURCE,shape) || shape[0] || shape[1]!=1 || shape[2] || shape[3]) goto done;
    stage="completion-allocation";
    rc=mp_allocate(MP_FRAME_SOURCE,&reply,sizeof plan.completion,1);
    if(rc || !reply) goto retained;
    rc=5;stage="completion-readback";
    if(native_size(reply)!=sizeof plan.completion || !ui_memory(reply,sizeof plan.completion,PROT_READ|PROT_WRITE)) goto retained;
    memcpy(reply,plan.completion,sizeof plan.completion); mp_set_source(reply,MP_FRAME_QUEUE);
    if(native_source(reply)!=MP_FRAME_QUEUE || native_size(reply)!=sizeof plan.completion ||
       memcmp(reply,plan.completion,sizeof plan.completion)) goto done;
    stage="completion-send";
    rc=native_send(MP_FRAME_SOURCE,reply);
    if(rc) goto done;
    reply=NULL; mp_frames++;
    pthread_mutex_lock(&core.mutex); core.stats.completed++; pthread_mutex_unlock(&core.mutex);
    dprintf(log_fd,"A7M5_DISPLAY_COMPLETED epoch=%lu owner=%#lx route=original-MP unit=%#x sequence=%u layout=%u source_physical=%#lx pixel_bytes=%lu metadata_byte=%u virtual_scanout=1 physical_ASIC=0\n",
            (unsigned long)mp_frames,(unsigned long)plan.pixels.bitmap,plan.unit,plan.sequence,plan.layout,
            (unsigned long)plan.pixels.physical,(unsigned long)plan.pixels.bytes,(unsigned)wire[0x18]);
    rc=0; goto done;
retained:
    mp_retained=(uintptr_t)(reply ? reply:message); reply=NULL; message=NULL; rc=5;
done:
    if(locked && a7m5_ui_raster_unlock()) rc=5;
    if(reply && native_free(MP_FRAME_SOURCE,reply)) mp_retained=(uintptr_t)reply;
    if(message) mp_retained=(uintptr_t)message;
    free(pixels);
    if(rc) {
        dprintf(log_fd,"A7M5_MP_SCANOUT_FAILURE stage=%s rc=%d copied=%d active=%u failed=%u engine1_workers=%lu engine1_barriers=%lu queue=%u/%u/%u/%u retained=%#lx\n",
                stage,rc,copied,progress.active_workers,progress.failed,(unsigned long)progress.engine_workers[1],
                (unsigned long)progress.engine_barriers[1],shape[0],shape[1],shape[2],shape[3],(unsigned long)mp_retained);
        if(copied) {
            char hex[129];
            for(unsigned i=0;i<64;i++) snprintf(hex+i*2,3,"%02x",wire[i]);
            dprintf(log_fd,"A7M5_MP_SCANOUT_WIRE64 %s\n",hex);
        }
        rejected("original-MP-frame-resource-work-copy-publish-or-reply");
    }
    return rc;
}
static void *mp_queue(void *unused)
{
    (void)unused;
    for(;;) {
        void *message=NULL;
        int rc=mp_receive(MP_FRAME_QUEUE,&message,-1);
        if(rc || !message || mp_process(message)) {
            if(rc && message) mp_retained=(uintptr_t)message;
            dprintf(log_fd,"A7M5_MP_SCANOUT_STOP receive_rc=%d frames=%lu retained=%#lx\n",rc,
                    (unsigned long)mp_frames,(unsigned long)mp_retained);
            break;
        }
    }
    return NULL;
}
int a7m5_display_start_mp(const char *profile)
{
    if(!profile || strcmp(profile,MP_FRAME_PROFILE) || pthread_mutex_lock(&lifecycle)) return 5;
    int rc=5; uint32_t shape[4]={0};
    if(!attached || mode!=A7M5_DISPLAY_FUNCTIONAL_LCD || !ui_pin || mem_fd<0 ||
       mp_active || core.stats.failure || core.stats.outstanding || !held_osal) goto done;
    mp_receive=(void *)(osal.base+DISPLAY_OSAL_RCV_MSG_TMO);
    mp_stat=(void *)(osal.base+DISPLAY_OSAL_STAT_MSGQ);
    mp_allocate=(void *)(osal.base+DISPLAY_OSAL_VALLOC_MSG_WAIT);
    mp_set_source=(void *)(osal.base+DISPLAY_OSAL_SET_MSG_SRC);
    if(mp_stat(MP_FRAME_QUEUE,shape) || shape[0] || shape[1] || shape[2] || shape[3]) goto done;
    mp_owner=getpid(); mp_active=1;
    if(pthread_create(&mp_thread,NULL,mp_queue,NULL)) { mp_active=0; goto done; }
    dprintf(log_fd,"A7M5_MP_SCANOUT_STARTED profile=%s queue=%#x source=%#x process_lifetime=1 virtual=1 not_Sony_data=1 pixels_verified=0\n",
            profile,MP_FRAME_QUEUE,MP_FRAME_SOURCE);
    rc=0;
done:
    pthread_mutex_unlock(&lifecycle); return rc;
}
