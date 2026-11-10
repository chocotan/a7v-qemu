#define _GNU_SOURCE
#include <sys/mman.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
struct a7m5_ui_progress;
static int fixture_progress(struct a7m5_ui_progress *,unsigned);
static int fixture_raster_lock(void),fixture_raster_unlock(void);
static void *fixture_mmap(void *,size_t,int,int,int,off_t);
static int fixture_munmap(void *,size_t);
#define a7m5_ui_progress_wait fixture_progress
#define a7m5_ui_raster_trylock fixture_raster_lock
#define a7m5_ui_raster_unlock fixture_raster_unlock
#define mmap fixture_mmap
#define munmap fixture_munmap
#include "../../source/display/native.c"
#undef mmap
#undef munmap
#undef a7m5_ui_progress_wait
#undef a7m5_ui_raster_trylock
#undef a7m5_ui_raster_unlock
#include "../../source/ui/sha256.h"
static unsigned assertions,fault,request_frees,reply_frees,sends,maps,unmaps;
#define CHECK(e) do { assertions++; if(!(e)) abort(); } while(0)
static unsigned char source_pixels[640*480*2],lcd[0x200000];
static struct { uint32_t size,source; unsigned char body[MP_FRAME_BYTES]; } request;
static struct { uint32_t size,source; unsigned char body[16]; } response;
static int raster_held;
static unsigned queue_checks,lock_attempts;
static uint64_t source_physical=0x400001000ULL;
static uint32_t size_fixture(void *p) { CHECK(p==request.body || p==response.body); return p==request.body?request.size:response.size; }
static uint32_t source_fixture(void *p) { CHECK(p==request.body || p==response.body); return p==request.body?request.source:response.source; }
static int free_fixture(uint32_t q,void *p)
{
    if(p==request.body) { CHECK(q==MP_FRAME_QUEUE && !raster_held); request_frees++; if(fault==5)return -51; memset(p,0xdd,MP_FRAME_BYTES); }
    else { CHECK(p==response.body && q==MP_FRAME_SOURCE); reply_frees++; }
    return 0;
}
static int send_fixture(uint32_t q,void *p)
{
    CHECK(q==MP_FRAME_SOURCE && p==response.body && request_frees==1 && !raster_held);
    CHECK(response.source==MP_FRAME_QUEUE && response.size==16);
    CHECK(response.body[0]==1 && response.body[1]==0x11);
    CHECK(!memcmp(lcd,"M5LCD001",8));
    struct a7m5_display_lcd_header h;memcpy(&h,lcd,sizeof h);
    CHECK(h.pixel_bytes==sizeof source_pixels && h.source_physical==source_physical);
    CHECK(!memcmp(lcd+(h.slot_physical-core.lcd.begin),source_pixels,sizeof source_pixels));
    sends++;return fault==8 ? -52:0;
}
static int allocate_fixture(uint32_t q,void **p,int bytes,int wait)
{
    CHECK(q==MP_FRAME_SOURCE && bytes==16 && wait==1 && request_frees==1);
    if(fault==7)return -53;
    memset(&response,0,sizeof response);response.size=bytes;*p=response.body;return 0;
}
static void set_source_fixture(void *p,uint32_t q) { CHECK(p==response.body);response.source=q; }
static int stat_fixture(uint32_t q,uint32_t *shape)
{
    CHECK(q==A7M5_UI_DRAW_QUEUE+1 || q==MP_FRAME_SOURCE);memset(shape,0,16);shape[1]=fault==9?2:1;
    if(q==A7M5_UI_DRAW_QUEUE+1) {
        queue_checks++;
        if((fault==10 && queue_checks<=3) || (fault==14 && raster_held && queue_checks<=3) || fault==16) shape[1]=0;
        if(fault==11 && queue_checks<=3) shape[0]=1;
        if(fault==13) shape[2]=1;
    }
    return 0;
}
static int fixture_progress(struct a7m5_ui_progress *p,unsigned timeout)
{ CHECK(timeout==0);memset(p,0,sizeof *p);p->engine_workers[1]=3;p->engine_barriers[1]=fault==2?0:1;p->failed=fault==15;return 0; }
static int fixture_raster_lock(void) {
    CHECK(!raster_held);lock_attempts++;
    if(fault==12 && lock_attempts<=2) return 5;
    raster_held=1;return 0;
}
static int fixture_raster_unlock(void) { CHECK(raster_held);raster_held=0;return 0; }
static void *fixture_mmap(void *a,size_t n,int prot,int flags,int fd,off_t off)
{
    (void)a;(void)fd;CHECK(prot==PROT_READ && flags==MAP_SHARED && (uint64_t)off==source_physical && n==sizeof source_pixels && raster_held);
    maps++;if(fault==3)return MAP_FAILED;
    if(fault==4 && maps==2)source_pixels[0]^=1;
    return source_pixels;
}
static int fixture_munmap(void *p,size_t n) { (void)n;CHECK(p==source_pixels);unmaps++;return 0; }
static int lcd_map(void *u,uint64_t a,size_t n,int write,struct a7m5_ui_map *m)
{ (void)u;(void)write;if(fault==6)return 5;if(a<core.lcd.begin || a-core.lcd.begin>sizeof lcd-n)return 5;*m=(struct a7m5_ui_map){lcd+(a-core.lcd.begin),n,0,0};return 0; }
static int lcd_unmap(void *u,struct a7m5_ui_map *m) { (void)u;memset(m,0,sizeof *m);return 0; }
static int forbidden_done(void *u,uintptr_t owner,uint64_t epoch) { (void)u;(void)owner;(void)epoch;abort(); }
static void p16(void *p,uint16_t v) { memcpy(p,&v,2); }
static void p32(void *p,uint32_t v) { memcpy(p,&v,4); }
static void p64(void *p,uint64_t v) { memcpy(p,&v,8); }
static void initialize(void)
{
    memset(request.body,0,sizeof request.body);request.size=sizeof request.body;request.source=MP_FRAME_SOURCE;
    p32(request.body,0x1100);p32(request.body+4,0x406);p32(request.body+12,1);p32(request.body+16,1);
    p32(request.body+0x18,0x10001);p16(request.body+0x20,640);p16(request.body+0x22,480);
    p16(request.body+0x28,640);p16(request.body+0x2a,480);p32(request.body+0x878,0x834);
    uintptr_t frame=obj.base+0x331330;
    for(unsigned i=0;i<2;i++) {
        unsigned char *space=(void *)(frame+0x1098+i*0x38),*b=(void *)(frame+0x1178+i*0x30);
        memset(space,0,0x28);memset(b,0,0x30);p32(space+4,0x70d);p32(space+8,0x406+i);
        p64(space+16,source_physical+i*0x100000);p64(space+24,0x12c000);
        p64(b,(uintptr_t)space);p64(b+8,source_physical+i*0x100000);p64(b+16,sizeof source_pixels);
        p16(b+28,640);p16(b+30,480);p16(b+32,640);p16(b+34,480);p16(b+40,640);p16(b+42,480);
    }
}
static void test_frame_decoder(void)
{
    for(unsigned variant=0;variant<23;variant++) {
        initialize();struct mp_frame_resource resources[2];CHECK(!mp_original_resources(resources));
        uint32_t q=MP_FRAME_QUEUE,src=MP_FRAME_SOURCE;size_t bytes=MP_FRAME_BYTES;
        switch(variant) {
        case 1:q++;break;case 2:src++;break;case 3:bytes--;break;
        case 4:p32(request.body,0x1101);break;case 5:p32(request.body+4,0x408);break;
        case 6:p32(request.body+8,1);break;case 7:request.body[0x14]=1;break;
        case 8:request.body[0x87c]=1;break;case 9:p32(request.body+0x878,1);break;
        case 10:p16(request.body+0x20,800);break;
        case 11:p32(resources[1].space+8,0x406);break;
        case 12:resources[0].owner++;break;case 13:p64(resources[0].descriptor+8,0);break;
        case 14:p64(resources[0].descriptor+8,source_physical+32);break;
        case 15:p64(resources[0].space+24,32);break;
        case 16:p32(resources[0].descriptor+24,1);break;
        case 17:p16(resources[0].descriptor+32,320);break;
        case 18:p16(resources[0].descriptor+40,320);break;
        case 19:p64(resources[0].descriptor+16,32);break;
        case 20:request.body[0x18]=2;break;
        case 21:request.body[0x19]=1;break;
        case 22:request.body[0x1a]=0;break;
        }
        struct mp_frame_plan plan,before;memset(&plan,0xa5,sizeof plan);before=plan;
        int rc=mp_frame_decode(q,src,request.body,bytes,resources,2,&plan);
        if(!variant)CHECK(!rc && plan.unit==0x406 && plan.pixels.physical==source_physical && plan.pixels.bytes==sizeof source_pixels);
        else CHECK(rc && !memcmp(&before,&plan,sizeof plan));
    }
}
int main(void)
{
    void *fake_original=calloc(1,0x340000);CHECK(fake_original);obj.base=(uintptr_t)fake_original;
    native_size=size_fixture;native_source=source_fixture;native_free=free_fixture;native_send=send_fixture;
    mp_stat=stat_fixture;mp_allocate=allocate_fixture;mp_set_source=set_source_fixture;mp_owner=getpid();
    test_frame_decoder();
    struct a7m5_ui_range ram={0x400000000ULL,0x402000000ULL},dmm={0x400001000ULL,0x400400000ULL};
    struct a7m5_display_profile p={A7M5_DISPLAY_FUNCTIONAL_LCD,&ram,&dmm,1,1,{0x401000000ULL,0x401200000ULL},-1};
    struct display_io io={NULL,lcd_map,lcd_unmap,forbidden_done};
    for(unsigned metadata=0;metadata<2;metadata++) for(fault=0;fault<17;fault++) {
        initialize();request.body[0x18]=(unsigned char)metadata;
        memset(lcd,0,sizeof lcd);memset(source_pixels,0x8f,sizeof source_pixels);
        request_frees=reply_frees=sends=maps=unmaps=queue_checks=lock_attempts=0;mp_retained=0;mp_frames=0;raster_held=0;
        CHECK(!display_core_init(&core,&p,&io));
        if(fault==1)request.source++;
        int rc=mp_process(request.body);
        CHECK(!raster_held);
        if(!fault || fault==10 || fault==11 || fault==12 || fault==14) {
            if(fault) CHECK(queue_checks>2 || lock_attempts>1);
            CHECK(!rc && mp_frames==1 && sends==1 && request_frees==1 && !reply_frees && !mp_retained);
            CHECK(core.stats.completed==1 && core.stats.published==1 && maps==2 && unmaps==2);
        } else {
            CHECK(rc && !mp_frames && !core.stats.completed);
            if(fault<5 || fault==9 || fault==13 || fault==15 || fault==16)CHECK(!request_frees && !sends && mp_retained==(uintptr_t)request.body);
            if(fault==5)CHECK(request_frees==1 && !sends && mp_retained==(uintptr_t)request.body);
            if(fault==6 || fault==7)CHECK(request_frees==1 && !sends);
            if(fault==8)CHECK(request_frees==1 && sends==1 && reply_frees==1);
        }
        CHECK(!display_core_destroy(&core));
    }
    free(fake_original);obj.base=0;
    printf("MP_NATIVE_SCANOUT_HOST_PASS assertions=%u original_OSAL=0 physical_ASIC=0\n",assertions);return 0;
}
