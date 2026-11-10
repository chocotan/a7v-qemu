/* Include native adapter to exercise its private installed backend without loading firmware. */
#define _GNU_SOURCE
#include "../../source/ui/native.c"
#include <assert.h>
#include <stdlib.h>
static unsigned assertions;
#define CHECK(e) do { assertions++; if(!(e)) abort(); } while(0)
static unsigned char memory[8192];
static int map_fixture(void *u,uint64_t a,size_t n,int w,struct a7m5_ui_map *m)
{ (void)u; (void)w; if(a<0x400000000ULL || n>sizeof memory || a-0x400000000ULL>sizeof memory-n) return 5;
  *m=(struct a7m5_ui_map){memory+(a-0x400000000ULL),n,0,0}; return 0; }
static int unmap_fixture(void *u,struct a7m5_ui_map *m) { (void)u; memset(m,0,sizeof *m); return 0; }
static unsigned queue_completions;
static int send_fixture(void *u,uint32_t s,const void *p,size_t n)
{
    (void)u;
    if(s) {
        CHECK(s==0x80826148 && n==4 && !*(const int32_t *)p);
        CHECK(memory[0]!=0x5a || memory[1]!=0x5a);
        queue_completions++;
    }
    return 1;
}
struct owned_draw { uint32_t source,bytes; unsigned char wire[A7M5_UI_DRAW_MAX]; };
static struct owned_draw *owned,*panel_owned;
static unsigned fixture_engine,received_case,free_fault,panel_fault,panel_stat_calls,panel_allocs,panel_sends,panel_frees;
static unsigned char panel_cache[100];
static int receive_fixture(uint32_t q,void **out,int32_t timeout)
{
    CHECK(q==A7M5_UI_DRAW_QUEUE+fixture_engine && timeout==-1 && !owned);
    owned=calloc(1,sizeof *owned); CHECK(owned);
    unsigned *header=(void *)owned->wire;
    owned->source=q; owned->bytes=received_case ? 40:72;
    header[0]=received_case==2 ? 5:received_case ? 4:0;
    header[1]=received_case+1; header[2]=received_case ? 0x80826148:0;
    if(!received_case) {
        unsigned *p=(void *)(owned->wire+16); uint64_t address=0x400000000ULL;
        memcpy(p,&address,8); p[4]=3; p[5]=2; p[6]=4; p[8]=0xfff0; p[9]=0xff00;
        ((unsigned char *)p)[0x26]=1;
    }
    received_case++; *out=owned->wire; return 0;
}
static uint32_t size_fixture(void *body)
{
    if(panel_owned && body==panel_owned->wire) return panel_fault==6 ? 255:panel_owned->bytes;
    CHECK(owned && body==owned->wire); return owned->bytes;
}
static uint32_t source_fixture(void *body)
{
    if(panel_owned && body==panel_owned->wire) return panel_owned->source;
    CHECK(owned && body==owned->wire); return owned->source;
}
static int free_fixture(uint32_t q,void *body)
{
    if(q==A7M5_UI_PANEL_QUEUE) {
        CHECK(panel_owned && body==panel_owned->wire); panel_frees++;
        if(panel_fault==8) return -83;
        free(panel_owned); panel_owned=NULL; return 0;
    }
    CHECK(q==A7M5_UI_DRAW_QUEUE+fixture_engine && owned && body==owned->wire);
    if(free_fault) return -71;
    free(owned); owned=NULL; return 0;
}
static int panel_stat_fixture(uint32_t q,uint32_t *shape)
{
    CHECK(q==A7M5_UI_PANEL_QUEUE); panel_stat_calls++; memset(shape,0,16);
    if(panel_fault==3) return -80;
    if(panel_fault==1 || (panel_fault==10 && panel_stat_calls==2)) return 0;
    shape[1]=1; if(panel_fault==2) shape[0]=1;
    return 0;
}
static int panel_allocate_fixture(uint32_t q,void **out,int bytes,int wait)
{
    CHECK(q==A7M5_UI_PANEL_QUEUE && bytes==256 && wait==1 && !panel_owned); panel_allocs++;
    if(panel_fault==4) return -81;
    panel_owned=calloc(1,sizeof *panel_owned); CHECK(panel_owned); panel_owned->bytes=256;
    *out=panel_owned->wire; return panel_fault==5 ? -81:0;
}
static void panel_set_source_fixture(void *body,uint32_t source)
{
    CHECK(panel_owned && body==panel_owned->wire && source==A7M5_UI_PANEL_SOURCE);
    panel_owned->source=source+(panel_fault==9);
}
static int panel_send_fixture(uint32_t q,void *body)
{
    CHECK(q==A7M5_UI_PANEL_QUEUE && panel_owned && body==panel_owned->wire); panel_sends++;
    CHECK(queue_applied==2 && queue_draw_tasks==1 && queue_completions==1);
    CHECK(memory[0]!=0x5a || memory[1]!=0x5a);
    CHECK(panel_owned->source==A7M5_UI_PANEL_SOURCE && panel_owned->bytes==256);
    const unsigned char *p=body;
    CHECK(p[0]==1 && !p[1] && !p[2] && !p[3] && p[4]==1 && p[5]==1);
    uint16_t width,height; memcpy(&width,p+12,2); memcpy(&height,p+14,2);
    CHECK(width==640 && height==480);
    for(unsigned i=16;i<256;i++) CHECK(!p[i]);
    if(panel_fault==7 || panel_fault==8) return -82;
    memcpy(panel_cache,p+4,sizeof panel_cache); free(panel_owned); panel_owned=NULL; return 0;
}
static void test_panel_publication(void)
{
    for(unsigned fault=0;fault<11;fault++) {
        struct a7m5_ui_range range={0x400000000ULL,0x400002000ULL};
        struct a7m5_ui_profile p={&range,&range,1,1,0,0,-1};
        struct a7m5_ui_io io={0,map_fixture,unmap_fixture,send_fixture};
        CHECK(!a7m5_ui_backend_init(&backend,&p,&io)); attached=1;
        memset(memory,0x5a,sizeof memory); memset(&progress,0,sizeof progress);
        CHECK(!a7m5_ui_display_retain());
        panel_enabled=1; panel_published=0; panel_retained=0; panel_checks=queue_draw_tasks=0;
        received_case=queue_completions=free_fault=0; panel_fault=fault;
        memset(panel_cache,0xa5,sizeof panel_cache);
        panel_stat_calls=panel_allocs=panel_sends=panel_frees=0;
        queue_received=queue_freed=queue_applied=queue_retained=0; queue_owner=getpid();
        queue_receive=receive_fixture; queue_size=size_fixture; queue_source=source_fixture; queue_release=free_fixture;
        queue_stat=panel_stat_fixture; queue_allocate=panel_allocate_fixture;
        queue_set_source=panel_set_source_fixture; queue_send=panel_send_fixture;
        CHECK(panel_publish()==5 && !panel_allocs && !panel_sends);
        CHECK(software_queue(NULL)==NULL && progress.failed && queue_applied==2 && queue_completions==1);
        if(!fault) {
            CHECK(panel_published && !panel_owned && panel_sends==1 && !panel_frees);
            CHECK(panel_cache[0]==1 && panel_cache[1]==1);
            CHECK(!panel_publish() && panel_sends==1);
        } else {
            CHECK(!panel_published);
            for(unsigned i=0;i<sizeof panel_cache;i++) CHECK(panel_cache[i]==0xa5);
            if(fault==1) CHECK(!panel_allocs && !panel_sends && !panel_owned);
            if(fault==2 || fault==3) CHECK(!panel_allocs && !panel_sends);
            if(fault==4) CHECK(panel_allocs==1 && !panel_owned && !panel_sends);
            if(fault==5 || fault==6 || fault==8) CHECK(panel_owned && panel_retained==(uintptr_t)panel_owned->wire);
            if(fault==7 || fault==9 || fault==10) CHECK(panel_frees==1 && !panel_owned && !panel_retained);
        }
        if(owned) { free(owned); owned=NULL; }
        if(panel_owned) { free(panel_owned); panel_owned=NULL; }
        panel_enabled=0; panel_retained=0;
        CHECK(!a7m5_ui_display_release()); attached=0; CHECK(!a7m5_ui_backend_destroy(&backend));
    }
    memset(&progress,0,sizeof progress); panel_published=0; queue_retained=0;
}
static void test_resident_queue(void)
{
    for(unsigned engine=0;engine<2;engine++) for(unsigned fault=0;fault<2;fault++) {
        fixture_engine=engine; dual_engine=engine;
        struct a7m5_ui_range range={0x400000000ULL,0x400002000ULL};
        struct a7m5_ui_profile p={&range,&range,1,1,0,0,-1};
        struct a7m5_ui_io io={0,map_fixture,unmap_fixture,send_fixture};
        CHECK(!a7m5_ui_backend_init(&backend,&p,&io)); attached=1;
        memset(memory,0x5a,sizeof memory); memset(&progress,0,sizeof progress);
        received_case=queue_completions=0; free_fault=fault;
        queue_received=queue_freed=queue_applied=queue_retained=0; queue_owner=getpid();
        queue_receive=receive_fixture; queue_size=size_fixture; queue_source=source_fixture;
        queue_release=free_fixture;
        CHECK(software_queue(engine ? &fixture_engine:NULL)==NULL && progress.failed && !progress.active_workers);
        if(!fault) {
            CHECK(queue_received==3 && queue_freed==3 && queue_applied==2 && !owned && !queue_retained);
            CHECK(progress.successful_workers==2 && progress.successful_barriers==1 && queue_completions==1);
        } else {
            CHECK(queue_received==1 && !queue_freed && !queue_applied && owned);
            CHECK(queue_retained==(uintptr_t)owned->wire && !queue_completions && !progress.successful_workers);
            CHECK(memory[0]==0x5a && memory[1]==0x5a);
            free(owned); owned=NULL;
        }
        attached=0; CHECK(!a7m5_ui_backend_destroy(&backend));
    }
    memset(&progress,0,sizeof progress); queue_retained=0; fixture_engine=0; dual_engine=0;
}
static void *parallel_engine_fill(void *argument)
{
    unsigned engine=*(unsigned *)argument;
    unsigned parameters[14]={0}; uint64_t physical=0x400000000ULL;
    memcpy(parameters,&physical,8); parameters[2]=engine*4; parameters[4]=4; parameters[5]=2;
    parameters[6]=8; parameters[8]=engine ? 0xff00ff00u:0xff0000ffu; parameters[9]=0xff00;
    ((unsigned char *)parameters)[0x26]=1;
    for(unsigned sequence=1;sequence<=32;sequence++)
        if(fill((int)engine,0,sequence,0,parameters)) return (void *)1;
    return NULL;
}
static void test_parallel_engines(void)
{
    struct a7m5_ui_range range={0x400000000ULL,0x400002000ULL};
    struct a7m5_ui_profile p={&range,&range,1,1,0,0,-1};
    struct a7m5_ui_io io={0,map_fixture,unmap_fixture,send_fixture};
    CHECK(!a7m5_ui_backend_init(&backend,&p,&io)); attached=1; dual_engine=1;
    memset(memory,0,sizeof memory); memset(&progress,0,sizeof progress);
    pthread_t threads[2]; unsigned engines[2]={0,1};
    for(unsigned i=0;i<2;i++) CHECK(!pthread_create(&threads[i],NULL,parallel_engine_fill,engines+i));
    for(unsigned i=0;i<2;i++) { void *result=(void *)1; CHECK(!pthread_join(threads[i],&result) && !result); }
    for(unsigned y=0;y<2;y++) for(unsigned x=0;x<8;x++) {
        uint16_t actual; memcpy(&actual,memory+(y*8+x)*2,2);
        CHECK(actual==(x<4 ? 0xf00f:0x0f0f));
    }
    CHECK(progress.successful_workers==64 && !progress.successful_barriers && !progress.failed && !progress.active_workers);
    CHECK(progress.engine_workers[0]==32 && progress.engine_workers[1]==32 &&
          !progress.engine_barriers[0] && !progress.engine_barriers[1]);
    dual_engine=0; attached=0; CHECK(!a7m5_ui_backend_destroy(&backend)); memset(&progress,0,sizeof progress);
}
int main(void)
{
    test_resident_queue(); test_panel_publication(); test_parallel_engines();
    struct a7m5_ui_range range={0x400000000ULL,0x400002000ULL};
    struct a7m5_ui_profile p={&range,&range,1,1,0,0,-1};
    struct a7m5_ui_io io={0,map_fixture,unmap_fixture,send_fixture};
    CHECK(!a7m5_ui_backend_init(&backend,&p,&io)); attached=1;
    struct a7m5_ui_progress state={0}; CHECK(!a7m5_ui_display_retain());
    CHECK(a7m5_ui_uninstall()==5); CHECK(!a7m5_ui_progress_wait(&state,0));
    unsigned fill_params[14]={0}; uint64_t physical=range.begin; memcpy(fill_params,&physical,8);
    fill_params[4]=3; fill_params[5]=2; fill_params[6]=4; fill_params[8]=0xfff0; fill_params[9]=0xff00;
    CHECK(fill(1,0,1,0,fill_params)==5 && !progress.successful_workers && !progress.failed);
    CHECK(!fill(0,0,1,0,fill_params));
    unsigned char flush_params[24]={0}; CHECK(!flush(0,0,2,0,flush_params));
    CHECK(!a7m5_ui_progress_wait(&state,1000));
    CHECK(state.successful_workers==2 && state.successful_barriers==1 && !state.active_workers && !state.failed);
    CHECK(!a7m5_ui_raster_trylock()); CHECK(a7m5_ui_raster_trylock()==5); CHECK(!a7m5_ui_raster_unlock());
    fill_params[7]=99; CHECK(fill(0,0,3,0,fill_params)==5);
    CHECK(a7m5_ui_progress_wait(&state,0)==5 && state.failed && state.successful_workers==2);
    CHECK(a7m5_ui_raster_trylock()==5); CHECK(a7m5_ui_display_retain()==5);
    CHECK(!a7m5_ui_display_release()); CHECK(a7m5_ui_display_release()==5);
    attached=0; CHECK(!a7m5_ui_backend_destroy(&backend));
    printf("UI_DISPLAY_BRIDGE_PASS assertions=%u\n",assertions); return 0;
}
