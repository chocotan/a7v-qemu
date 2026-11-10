/* Exercise the real native handoff wrapper with explicit host OSAL ownership fixtures.
 * No AArch64 entrypoint, native install, or completion is executed. */
#define _GNU_SOURCE
#include "../../source/display/native.c"
#include <assert.h>
static unsigned assertions,send_calls,free_calls;
#define CHECK(e) do { assertions++; if(!(e)) abort(); } while(0)
struct message_fixture { unsigned size,source; unsigned char body[40]; } message;
static int send_result,free_result;
static uint32_t size_fixture(void *p) { CHECK(p==message.body); return message.size; }
static uint32_t source_fixture(void *p) { CHECK(p==message.body); return message.source; }
static int send_fixture(uint32_t q,void *p) { CHECK(q==DISPLAY_QUEUE && p==message.body); send_calls++; return send_result; }
static int free_fixture(uint32_t q,void *p) { CHECK(q==DISPLAY_QUEUE && p==message.body); free_calls++; memset(p,0xdd,message.size); return free_result; }
static int unused_map(void *u,uint64_t a,size_t n,int w,struct a7m5_ui_map *m)
{ (void)u;(void)a;(void)n;(void)w;(void)m; abort(); }
static int unused_unmap(void *u,struct a7m5_ui_map *m) { (void)u;(void)m; abort(); }
static int forbidden_done(void *u,uintptr_t owner,uint64_t epoch) { (void)u;(void)owner;(void)epoch; abort(); }
int main(void)
{
    CHECK(original_dataflow_import(0x180001000,0x180001000,0x170000000));
    CHECK(original_dataflow_import(0x170000000+DISPLAY_DF_LAZY_PLT,0x180001000,0x170000000));
    CHECK(!original_dataflow_import(0x190001000,0x180001000,0x170000000));
    CHECK(!original_dataflow_import(0x171000000+DISPLAY_DF_LAZY_PLT,0x180001000,0x170000000));
    struct a7m5_ui_range r={0x400000000ULL,0x400100000ULL},d={0x400001000ULL,0x400020000ULL};
    struct a7m5_display_profile p={A7M5_DISPLAY_FUNCTIONAL_LCD,&r,&d,1,1,{0x400040000ULL,0x400050000ULL},-1};
    struct display_io io={0,unused_map,unused_unmap,forbidden_done};
    native_send=send_fixture; native_free=free_fixture; native_size=size_fixture; native_source=source_fixture;
    for(unsigned scenario=0;scenario<6;scenario++) {
        CHECK(!display_core_init(&core,&p,&io));
        unsigned char view[0x198]={0},body[40]={1}; uintptr_t vptr=0x110000000;
        df.base=vptr-DISPLAY_MSG_VPTR; memcpy(view,&vptr,8);
        uint32_t type=2,source=DISPLAY_QUEUE; uint16_t bytes=40;
        memcpy(view+8,&type,4); memcpy(view+12,&bytes,2); memcpy(view+16,&source,4);
        struct fc_update record={32,3,3,{0,0,3,3},0x400001008ULL};
        struct fc_pixels frame={0xabc,record.physical,24,3,3,4,1};
        memcpy(body+16,&record,24); message.size=40; message.source=source; memcpy(message.body,body,40);
        unsigned char *pixels=malloc(24); CHECK(pixels); memset(pixels,0x75,24);
        local.pending=display_prepare(&core,0x555,&record,&frame,pixels); CHECK(local.pending);
        send_result=scenario==4?5:0; free_result=scenario==3?5:0;
        if(scenario==5) message.size=39;
        CHECK(display_native_send(DISPLAY_QUEUE,message.body)==send_result);
        CHECK(!local.pending);
        if(scenario==4 || scenario==5) {
            CHECK(!core.stats.outstanding && core.stats.failure && !memcmp(message.body,body,40));
            if(scenario==5) { CHECK(!display_native_receiver_free(DISPLAY_QUEUE,message.body,view)); a7m5_display_thread_leave(); }
            CHECK(!display_core_destroy(&core)); continue;
        }
        memcpy(view+24,message.body,40);
        if(scenario==1) { message.source++; memcpy(view+16,&message.source,4); }
        if(scenario==2) view[30]^=1;
        CHECK(display_native_receiver_free(DISPLAY_QUEUE,message.body,view)==free_result);
        for(unsigned i=0;i<40;i++) CHECK(message.body[i]==0xdd);
        if(scenario==1 || scenario==2) CHECK(!core.stats.outstanding && !local.arrival.ticket && core.stats.failure);
        else { CHECK(local.arrival.ticket && core.stats.outstanding==1); CHECK(!memcmp(local.arrival.body,body,40)); }
        a7m5_display_thread_leave(); CHECK(!core.stats.outstanding && !core.stats.completed);
        CHECK(!display_core_destroy(&core));
    }
    CHECK(send_calls==6 && free_calls==5);
    printf("NATIVE_HANDOFF_HOST_PASS assertions=%u real_original_abi_executed=0\n",assertions); return 0;
}
