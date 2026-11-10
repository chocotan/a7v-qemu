#define _GNU_SOURCE
#include "internal.h"
#include "abi.h"
#include "../ui/sha256.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static unsigned checks;
static const char *artifact_dir;
#define CHECK(x) do { __atomic_add_fetch(&checks,1,__ATOMIC_RELAXED); if(!(x)) { fprintf(stderr,"FAIL line=%d: %s\n",__LINE__,#x); abort(); } } while(0)
#define BASE 0x400000000ULL
struct fixture { struct display_core c; int fd; unsigned maps,unmaps,live,done; int corrupt,fail_map,fail_unmap,reenter,done_fail; };
static const struct a7m5_ui_range ram={BASE,BASE+0x100000},dmm={BASE+0x1000,BASE+0x20000};
static struct fc_update record={32,3,3,{32,0,3,3},BASE+0x1008};
static struct fc_pixels frame={0x12345678,BASE+0x1008,24,3,3,4,1};
static unsigned char expected[24];
static void packet(unsigned char b[40]) { memset(b,0,40); b[0]=1; memcpy(b+16,&record,24); }
static int map_io(void *v,uint64_t address,size_t n,int write,struct a7m5_ui_map *out)
{
    struct fixture *f=v; f->maps++;
    if(f->fail_map && f->maps==(unsigned)f->fail_map) return 5;
    size_t at=(size_t)(address-f->c.lcd.begin),base=at&~4095UL,offset=at-base,length=(offset+n+4095)&~4095UL;
    if(f->corrupt && !write && at>=4096) { unsigned char wrong=expected[0]^1; CHECK(pwrite(f->fd,&wrong,1,(off_t)at)==1); }
    void *p=mmap(0,length,PROT_READ|(write?PROT_WRITE:0),MAP_SHARED,f->fd,(off_t)base);
    if(p==MAP_FAILED) return 5;
    *out=(struct a7m5_ui_map){(unsigned char *)p+offset,length-offset,p,length}; f->live++; return 0;
}
static int unmap_io(void *v,struct a7m5_ui_map *m)
{
    struct fixture *f=v;
    if(f->fail_unmap) { f->fail_unmap--; return 5; }
    if(munmap(m->mapping,m->length)) return 5;
    f->unmaps++; f->live--; memset(m,0,sizeof *m); return 0;
}
static void cycle(struct fixture *,uintptr_t);
static int done_io(void *v,uintptr_t owner,uint64_t epoch)
{
    struct fixture *f=v; CHECK(owner==0xabc && epoch>0 && !f->live);
    struct a7m5_display_lcd_header h; unsigned char readback[24],digest[32];
    CHECK(pread(f->fd,&h,sizeof h,0)==sizeof h);
    CHECK(!memcmp(h.magic,"M5LCD001",8) && h.sequence && !(h.sequence&1) && h.epoch==epoch);
    CHECK(h.bitmap==frame.bitmap && h.source_physical==frame.physical && h.width==3 && h.height==3 && h.row_pixels==4);
    CHECK(pread(f->fd,readback,24,(off_t)(h.slot_physical-f->c.lcd.begin))==24);
    CHECK(!memcmp(readback,expected,24)); ui_sha256(readback,24,digest); CHECK(!memcmp(digest,h.sha256,32));
    static int saved;
    if(!saved) {
        char path[1024]; snprintf(path,sizeof path,"%s/host-lcd-region.bin",artifact_dir);
        int fd=open(path,O_CREAT|O_EXCL|O_WRONLY,0600); CHECK(fd>=0);
        unsigned char block[4096];
        for(off_t at=0;at<0x10000;at+=sizeof block) {
            CHECK(pread(f->fd,block,sizeof block,at)==sizeof block);
            CHECK(write(fd,block,sizeof block)==sizeof block);
        }
        CHECK(!fsync(fd) && !close(fd)); saved=1;
    }
    f->done++;
    if(f->reenter) { f->reenter=0; cycle(f,0x777); }
    return f->done_fail?5:0;
}
static void init(struct fixture *f,const char *dir)
{
    memset(f,0,sizeof *f); char path[1024]; snprintf(path,sizeof path,"%s/lcd-XXXXXX",dir);
    f->fd=mkstemp(path); CHECK(f->fd>=0 && !unlink(path) && !ftruncate(f->fd,0x10000));
    struct a7m5_display_profile p={A7M5_DISPLAY_FUNCTIONAL_LCD,&ram,&dmm,1,1,{BASE+0x40000,BASE+0x50000},-1};
    struct display_io io={f,map_io,unmap_io,done_io}; CHECK(!display_core_init(&f->c,&p,&io));
}
static void close_fixture(struct fixture *f)
{
    CHECK(!f->c.stats.outstanding && !f->c.waiting);
    CHECK(!display_core_destroy(&f->c)); CHECK(!f->live && !close(f->fd));
}
static struct display_ticket *ticket(struct fixture *f)
{
    unsigned char *pixels=malloc(24); CHECK(pixels); memcpy(pixels,expected,24);
    struct display_ticket *t=display_prepare(&f->c,0xabc,&record,&frame,pixels); CHECK(t); return t;
}
static struct display_ticket *handoff(struct fixture *f,uintptr_t allocation)
{
    unsigned char b[40]; packet(b); struct display_ticket *t=ticket(f);
    CHECK(!display_bind(&f->c,t,allocation,DISPLAY_QUEUE,DISPLAY_QUEUE,b,40));
    display_sent(&f->c,t,0);
    t=display_transfer(&f->c,allocation,0x123,DISPLAY_QUEUE,DISPLAY_QUEUE,b,40); CHECK(t);
    display_receiver_freed(&f->c,t,0); return t;
}
static void cycle(struct fixture *f,uintptr_t allocation)
{
    unsigned char b[40]; packet(b); struct display_ticket *t=handoff(f,allocation);
    CHECK(!display_consume(&f->c,t,0x123,0x77,0x88,0xabc,DISPLAY_QUEUE,b,40));
    display_drop(&f->c,t);
}
struct receiver_args { struct fixture *f; pthread_barrier_t *barrier; int result; };
static void *receiver(void *v)
{
    struct receiver_args *a=v; unsigned char b[40]; packet(b);
    struct display_ticket *t=display_transfer(&a->f->c,0x4321,0x123,DISPLAY_QUEUE,DISPLAY_QUEUE,b,40); CHECK(t);
    display_receiver_freed(&a->f->c,t,0); pthread_barrier_wait(a->barrier);
    a->result=display_consume(&a->f->c,t,0x123,0x77,0x88,0xabc,DISPLAY_QUEUE,b,40);
    display_drop(&a->f->c,t); return 0;
}
static void core_tests(const char *dir)
{
    for(unsigned i=0;i<24;i++) expected[i]=(unsigned char)(i*37+9);
    struct fixture f; unsigned char b[40]; packet(b);
    init(&f,dir); CHECK(!display_register(&f.c,0x77,0x88,0x88));
    cycle(&f,0x4321); cycle(&f,0x4321); /* same allocation, physical and record; distinct epochs */
    CHECK(f.c.epoch==2 && f.c.stats.completed==2 && f.done==2 && f.c.lcd_sequence==4);
    CHECK(!display_transfer(&f.c,0x4321,0x123,DISPLAY_QUEUE,DISPLAY_QUEUE,b,40));
    close_fixture(&f);
    init(&f,dir); CHECK(!display_register(&f.c,0x77,0x88,0x88)); f.reenter=1; cycle(&f,0x4321);
    CHECK(f.done==2 && f.c.stats.completed==2 && f.c.stats.prepared==2); close_fixture(&f);
    for(int fail=0;fail<2;fail++) {
        init(&f,dir); CHECK(!display_register(&f.c,0x77,0x88,0x88));
        struct display_ticket *t=ticket(&f); CHECK(!display_bind(&f.c,t,0x4321,DISPLAY_QUEUE,DISPLAY_QUEUE,b,40));
        pthread_barrier_t barrier; CHECK(!pthread_barrier_init(&barrier,0,2));
        struct receiver_args args={&f,&barrier,-1}; pthread_t thread;
        CHECK(!pthread_create(&thread,0,receiver,&args)); pthread_barrier_wait(&barrier);
        display_sent(&f.c,t,fail?5:0); CHECK(!pthread_join(thread,0)); CHECK(!pthread_barrier_destroy(&barrier));
        CHECK(args.result==(fail?5:0)); CHECK(f.done==(unsigned)!fail); close_fixture(&f);
    }
    for(unsigned scenario=0;scenario<10;scenario++) {
        init(&f,dir);
        if(scenario!=0) CHECK(!display_register(&f.c,0x77,0x88,0x88));
        struct display_ticket *t=handoff(&f,0x4321);
        uintptr_t df=0x123,cb=0x88,owner=0xabc; uint32_t source=DISPLAY_QUEUE; unsigned char wrong[40]; packet(wrong);
        if(scenario==0) CHECK(!display_register(&f.c,0x77,0x88,0x88)); /* message before registration */
        if(scenario==1) df++;
        if(scenario==2) cb++;
        if(scenario==3) owner++;
        if(scenario==4) source++;
        if(scenario==5) wrong[24]^=1;
        if(scenario==6) f.corrupt=1;
        if(scenario==7) f.fail_map=(int)f.maps+3;
        if(scenario==8) display_receiver_freed(&f.c,t,5);
        if(scenario==9) { f.done_fail=1; }
        CHECK(display_consume(&f.c,t,df,0x77,cb,owner,source,wrong,40)==5);
        CHECK(!f.c.stats.completed); CHECK(f.done==(scenario==9?1u:0u));
        display_drop(&f.c,t); close_fixture(&f);
    }
    init(&f,dir); CHECK(!display_register(&f.c,0x77,0x88,0x88));
    struct display_ticket *t=handoff(&f,0x4321);
    CHECK(!display_consume(&f.c,t,0x123,0x77,0x88,0xabc,DISPLAY_QUEUE,b,40));
    CHECK(display_consume(&f.c,t,0x123,0x77,0x88,0xabc,DISPLAY_QUEUE,b,40)==5);
    CHECK(f.done==1 && f.c.stats.completed==1); display_drop(&f.c,t); close_fixture(&f);
    init(&f,dir); t=ticket(&f);
    CHECK(display_bind(&f.c,t,0x4321,DISPLAY_QUEUE,DISPLAY_QUEUE+1,b,40)==5);
    display_drop(&f.c,t); CHECK(!f.done); close_fixture(&f);
    init(&f,dir); t=ticket(&f); CHECK(!display_bind(&f.c,t,0x4321,DISPLAY_QUEUE,DISPLAY_QUEUE,b,40));
    display_sent(&f.c,t,5); CHECK(!f.done); close_fixture(&f);
    init(&f,dir); CHECK(!display_register(&f.c,0x77,0x88,0x88)); t=handoff(&f,0x4321); f.fail_unmap=1;
    CHECK(display_consume(&f.c,t,0x123,0x77,0x88,0xabc,DISPLAY_QUEUE,b,40)==5);
    CHECK(f.c.retained_count==1 && !f.done); display_drop(&f.c,t); close_fixture(&f);
    init(&f,dir); unsigned char *pixels=malloc(24); memcpy(pixels,expected,24);
    CHECK(!display_observe(&f.c,0xabc,&record,&frame,pixels)); CHECK(f.c.stats.published==1 && !f.done && !f.c.stats.completed);
    close_fixture(&f);
}
static unsigned protect_calls,fail_protect;
int __real_mprotect(void *,size_t,int);
int __wrap_mprotect(void *p,size_t n,int prot)
{
    protect_calls++;
    if(fail_protect && protect_calls==fail_protect) { errno=EPERM; return -1; }
    return __real_mprotect(p,n,prot);
}
__attribute__((aligned(16))) static void target(void) { }
static void patch_tests(void)
{
    uint32_t word;
    CHECK(!display_bl(0x10000000,0x17fffffc,&word) && word==0x95ffffff);
    CHECK(!display_bl(0x10000000,0x08000000,&word) && word==0x96000000);
    CHECK(display_bl(0x10000000,0x18000000,&word)==5 && display_bl(1,4,&word)==5);
    for(unsigned failure=0;failure<2;failure++) {
        uint32_t *p=mmap(0,4096,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0); CHECK(p!=MAP_FAILED);
        *p=0x94000000; CHECK(!mprotect(p,4096,PROT_READ|PROT_EXEC));
        struct display_code code={0}; uintptr_t site=(uintptr_t)p,to=(uintptr_t)target; uint32_t original=*p;
        protect_calls=0; fail_protect=failure?3:0;
        CHECK(display_code_install(&code,&site,&original,&to,1,0)==(failure?6:0));
        CHECK(code.live && *p!=original);
        fail_protect=0; CHECK(!display_code_restore(&code)); CHECK(*p==original && !code.live);
        CHECK(ui_memory(p,4096,PROT_READ|PROT_EXEC) && !ui_memory(p,4096,PROT_WRITE)); CHECK(!munmap(p,4096));
    }
    size_t arena_bytes=0x10000000;
    unsigned char *arena=mmap(0,arena_bytes,PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    CHECK(arena!=MAP_FAILED);
    uint32_t *p=(uint32_t *)(arena+0x08000000);
    void *hole=(unsigned char *)p+0x23000;
    CHECK(!mprotect(p,4096,PROT_READ|PROT_WRITE)); *p=0x94000000;
    CHECK(!mprotect(p,4096,PROT_READ|PROT_EXEC) && !munmap(hole,4096));
    struct display_code code={0}; uintptr_t site=(uintptr_t)p,to=(uintptr_t)target; uint32_t original=*p;
    CHECK(!display_code_install(&code,&site,&original,&to,1,0));
    CHECK(code.trampoline_count==1 && code.trampolines[0]==hole);
    CHECK(!display_code_restore(&code) && *p==original);
    CHECK(!munmap(arena,arena_bytes));
}
int main(int argc,char **argv)
{
    CHECK(argc==2); artifact_dir=argv[1]; core_tests(argv[1]); patch_tests();
    printf("DISPLAY_HOST_PASS assertions=%u real_nonuniform_LCD_copy=1 stable_epoch_readback=1 native_VM=0\n",checks);
    return 0;
}
