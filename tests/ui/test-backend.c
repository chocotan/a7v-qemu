#define _GNU_SOURCE
#include "backend.h"
#include "worker-queue.h"
#include "firmware-abi.h"
#include "sha256.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

static unsigned checks;
#define CHECK(x) do { checks++; assert(x); } while(0)
#define RAM 0x200000000ULL
struct fixture {
    struct a7m5_ui_backend b;
    unsigned char pixels[0x10000];
    int maps,unmaps,active,fail_map,fail_unmap,short_map,sends,callbacks,send_success,trace;
    uint32_t expected_sequence;
    uint64_t expected_argument;
};
static struct fixture *current;
static int map(void *p,uint64_t a,size_t n,int write,struct a7m5_ui_map *m)
{
    struct fixture *f=p; (void)write;
    int call=++f->maps;
    if(call==f->fail_map) return 5;
    CHECK(a>=RAM && a-RAM+n<=sizeof f->pixels);
    *m=(struct a7m5_ui_map){f->pixels+(a-RAM),call==f->short_map?n-1:n,0,n};
    f->active++; return 0;
}
static int unmap(void *p,struct a7m5_ui_map *m)
{
    struct fixture *f=p;
    CHECK(m->data && f->active>0);
    f->active--; f->unmaps++;
    m->data=0;
    return f->unmaps==f->fail_unmap?5:0;
}
static void unlocked(struct fixture *f)
{
    CHECK(!f->active);
    CHECK(!pthread_mutex_trylock(&f->b.mutex));
    CHECK(!pthread_mutex_unlock(&f->b.mutex));
}
static void callback(const void *p)
{
    struct fixture *f=current; unlocked(f);
    struct a7m5_ui_callback expected={f->expected_sequence,0,f->expected_argument};
    CHECK(!memcmp(p,&expected,16));
    CHECK(!f->trace && f->pixels[0]==0x1f && f->pixels[1]==0xab);
    f->callbacks++; f->trace=1;
}
static void unallowed_callback(const void *p) { (void)p; abort(); }
static int send(void *p,uint32_t source,const void *status,size_t size)
{
    struct fixture *f=p; unlocked(f);
    CHECK(source==0x80020002 && size==4 && !*(const int32_t *)status);
    CHECK(!f->callbacks || f->trace==1);
    f->sends++; f->trace=2;
    return f->send_success;
}
static void init(struct fixture *f)
{
    memset(f,0,sizeof *f); memset(f->pixels,0x5a,sizeof f->pixels);
    const struct a7m5_ui_range ram={RAM,RAM+sizeof f->pixels},dmm[2]={{RAM,RAM+0x2000},{RAM+0x3000,RAM+0x4000}};
    uintptr_t cb=(uintptr_t)callback;
    struct a7m5_ui_profile p={&ram,dmm,1,2,&cb,1,-1};
    struct a7m5_ui_io io={f,map,unmap,send};
    CHECK(!a7m5_ui_backend_init(&f->b,&p,&io));
    f->send_success=7; current=f;
}
static void finish(struct fixture *f) { CHECK(!f->active); CHECK(!a7m5_ui_backend_destroy(&f->b)); }
static void address(unsigned *p,uint64_t v) { memcpy(p,&v,8); }
static void setcb(unsigned *p,size_t at,uintptr_t cb,uint64_t arg)
{
    memcpy((char *)p+at,&cb,8); memcpy((char *)p+at+8,&arg,8);
}
static void fill_wire(unsigned p[14])
{
    memset(p,0,56); address(p,RAM);
    p[4]=2; p[5]=2; p[6]=4; p[8]=0xff12bcab; p[9]=0xff00;
}
static int run(struct fixture *f,unsigned op,const void *p,size_t bytes)
{
    return a7m5_ui_submit(&f->b,op,0,0,0x1234,0x80020002,p,bytes);
}
static void blit_wire(unsigned p[36])
{
    memset(p,0,144); address(p,RAM); address(p+14,RAM+0x1000);
    p[4]=2; p[5]=2; p[8]=4; p[9]=4; p[12]=4; p[18]=2; p[19]=2; p[22]=4;
    p[24]=p[25]=0x3f800000; ((unsigned char *)p)[0x72]=255;
}
static void test_profile(void)
{
    struct fixture f; init(&f);
    CHECK(a7m5_ui_physical_ok(&f.b,RAM+1,0x1fff));
    CHECK(!a7m5_ui_physical_ok(&f.b,RAM+1,0x2000));
    CHECK(!a7m5_ui_physical_ok(&f.b,RAM+0x2000,1));
    CHECK(!a7m5_ui_physical_ok(&f.b,UINT64_MAX,2));
    CHECK(!a7m5_ui_physical_ok(&f.b,RAM,0));
    finish(&f);
    struct a7m5_ui_range ram={RAM,RAM+0x1000},bad={RAM,RAM+0x2000};
    struct a7m5_ui_profile p={&ram,&bad,1,1,0,0,-1};
    struct a7m5_ui_io io={&f,map,unmap,send};
    CHECK(a7m5_ui_backend_init(&f.b,&p,&io)==5);
    p.dmm=&ram; p.dmm_count=0; CHECK(a7m5_ui_backend_init(&f.b,&p,&io)==5);
    p.dmm_count=1; ram.begin++; CHECK(a7m5_ui_backend_init(&f.b,&p,&io)==5);
}
static void test_fill_callback(void)
{
    struct fixture f; unsigned p[14]; init(&f); fill_wire(p);
    p[2]=1; p[3]=1;
    CHECK(!run(&f,A7M5_UI_FILL,p,sizeof p));
    CHECK(f.pixels[10]==0x1f && f.pixels[11]==0xab && f.pixels[18]==0x1f && f.pixels[20]==0x1f);
    CHECK(f.pixels[0]==0x5a && f.pixels[14]==0x5a && f.maps==1 && f.unmaps==1 && f.sends==1);
    finish(&f);
    init(&f); fill_wire(p); p[7]=1;
    CHECK(!run(&f,A7M5_UI_FILL,p,sizeof p));
    CHECK(!memcmp(f.pixels,(unsigned char[]){0xab,0xbc,0x12,0xff,0xab,0xbc,0x12,0xff},8));
    CHECK(f.pixels[8]==0x5a && f.pixels[16]==0xab); finish(&f);
    init(&f); fill_wire(p); f.expected_sequence=0x89abcdef; f.expected_argument=0xfedcba9876543210ULL;
    setcb(p,0x28,(uintptr_t)callback,f.expected_argument);
    CHECK(!a7m5_ui_submit(&f.b,0,0,0,f.expected_sequence,0x80020002,p,sizeof p));
    CHECK(f.callbacks==1 && f.sends==1 && f.trace==2); finish(&f);
    init(&f); fill_wire(p); f.send_success=0;
    CHECK(run(&f,0,p,sizeof p)==5 && f.sends==1 && f.b.error.reason);
    CHECK(f.pixels[0]==0x1f); finish(&f);
    init(&f); fill_wire(p); ((unsigned char *)p)[0x26]=1;
    CHECK(!a7m5_ui_submit(&f.b,0,0,0,1,0,p,sizeof p) && !f.sends && f.pixels[0]==0x1f); finish(&f);
}
static void test_reject(void)
{
    for(unsigned which=0;which<9;which++) {
        struct fixture f; unsigned p[14]; init(&f); fill_wire(p);
        switch(which) {
        case 0:p[7]=2;break; case 1:((unsigned char *)p)[0x24]=2;break;
        case 2:p[4]=5;break; case 3:address(p,RAM+0x2000);break;
        case 4:setcb(p,0x28,(uintptr_t)unallowed_callback,0);break;
        case 5:address(p,UINT64_MAX-5);break;
        case 6:p[5]=UINT32_MAX;break;
        case 7:((unsigned char *)p)[0x26]=2;break;
        default:p[6]=0;
        }
        CHECK(run(&f,0,p,sizeof p)==5 && !f.sends && !f.maps && f.b.error.bytes==sizeof p);
        CHECK(!memcmp(f.b.error.parameters,p,sizeof p));
        for(size_t i=0;i<sizeof f.pixels;i++) CHECK(f.pixels[i]==0x5a);
        unsigned flush[6]={0}; CHECK(run(&f,4,flush,sizeof flush)==5 && !f.sends);
        finish(&f);
    }
    for(unsigned which=0;which<5;which++) {
        struct fixture f; unsigned p[14]; init(&f); fill_wire(p);
        CHECK(a7m5_ui_submit(&f.b,which==0?6:0,which==1,which==2,0,0,
                            which==3?0:p,sizeof p-(which==4))==5);
        CHECK(!f.maps && !f.sends); finish(&f);
    }
}
static void test_blit_stretch_glyph(void)
{
    struct fixture f; unsigned p[36]; init(&f); blit_wire(p);
    for(size_t i=0;i<64;i++) f.pixels[0x1000+i]=(unsigned char)i;
    p[2]=1; p[3]=1; p[16]=1; p[17]=1;
    CHECK(!run(&f,1,p,sizeof p));
    CHECK(!memcmp(f.pixels+10,f.pixels+0x100a,4) && !memcmp(f.pixels+18,f.pixels+0x1012,4));
    CHECK(f.pixels[14]==0x5a && f.pixels[8]==0x5a); finish(&f);
    const uint16_t colours[4]={0xf00f,0x0f0f,0x00ff,0xffff};
    for(unsigned variant=0;variant<4;variant++) {
        init(&f); blit_wire(p); p[4]=p[5]=4;
        ((unsigned char *)p)[0x74]=variant&1;
        p[24]=p[25]=variant&1 ? 0x3f800000:0;
        memcpy(f.pixels+0x1000,colours,4); memcpy(f.pixels+0x1008,colours+2,4);
        CHECK(!run(&f,variant<2?1:2,p,sizeof p));
        for(unsigned y=0;y<4;y++) for(unsigned x=0;x<4;x++) {
            uint16_t value; memcpy(&value,f.pixels+(y*4+x)*2,2);
            CHECK(value==colours[(y/2)*2+x/2]);
        }
        finish(&f);
    }
    init(&f); blit_wire(p); p[23]=2; p[27]=0xff0000ff;
    ((unsigned char *)p)[0x70]=1; ((unsigned char *)p)[0x76]=14;
    memset(f.pixels,0,32); f.pixels[0x1000]=0; f.pixels[0x1001]=255; f.pixels[0x1004]=255; f.pixels[0x1005]=0;
    CHECK(!run(&f,1,p,sizeof p));
    CHECK(!f.pixels[0] && !f.pixels[1] && f.pixels[2]==0x0f && f.pixels[3]==0xf0 && f.pixels[8]==0x0f); finish(&f);
    for(unsigned alpha_byte=0;alpha_byte<3;alpha_byte++) {
        init(&f); blit_wire(p); ((unsigned char *)p)[0x70]=1;
        ((unsigned char *)p)[0x73]=alpha_byte ? 255:0;
        if(alpha_byte==2) { p[24]=p[25]=0;((unsigned char *)p)[0x74]=1; }
        const uint16_t original[4]={0xf00f,0xf008,0xf000,0xffff};
        const uint16_t blue=0x00ff;
        for(unsigned i=0;i<16;i++) memcpy(f.pixels+i*2,&blue,2);
        memcpy(f.pixels+0x1000,original,4); memcpy(f.pixels+0x1008,original+2,4);
        CHECK(!run(&f,1,p,sizeof p));
        uint16_t a,b,c,d; memcpy(&a,f.pixels,2); memcpy(&b,f.pixels+2,2);
        memcpy(&c,f.pixels+8,2); memcpy(&d,f.pixels+10,2);
        CHECK(a==0xf00f && b==0x807f && c==0x00ff && d==0xffff);
        finish(&f);
    }
    for(unsigned factor=0;factor<3;factor++) {
        const unsigned char factors[3]={0,137,255};
        const uint16_t expected[3][4]={{0x000f,0x007f,0x00ff,0x000f},
                                     {0x800f,0x407f,0x00ff,0x888f},
                                     {0xf00f,0x807f,0x00ff,0xffff}};
        const uint16_t original[4]={0xf00f,0xf008,0xf000,0xffff},blue=0x00ff;
        init(&f);blit_wire(p);((unsigned char *)p)[0x70]=2;((unsigned char *)p)[0x73]=factors[factor];
        for(unsigned i=0;i<16;i++)memcpy(f.pixels+i*2,&blue,2);
        memcpy(f.pixels+0x1000,original,4);memcpy(f.pixels+0x1008,original+2,4);
        CHECK(!run(&f,1,p,sizeof p));
        uint16_t a,b,c,d;memcpy(&a,f.pixels,2);memcpy(&b,f.pixels+2,2);
        memcpy(&c,f.pixels+8,2);memcpy(&d,f.pixels+10,2);
        CHECK(a==expected[factor][0] && b==expected[factor][1] && c==expected[factor][2] && d==expected[factor][3]);
        finish(&f);
    }
    for(unsigned flag_case=0;flag_case<3;flag_case++) {
        init(&f); blit_wire(p); ((unsigned char *)p)[0x70]=flag_case==2 ? 3:flag_case==1 ? 0:1;
        ((unsigned char *)p)[0x73]=flag_case ? 255:1;
        CHECK(run(&f,1,p,sizeof p)==5 && !f.maps && !f.sends); finish(&f);
    }
    for(unsigned field=0;field<7;field++) {
        init(&f); blit_wire(p);
        switch(field) { case 0:p[23]=9;break; case 1:((unsigned char *)p)[0x70]=3;break;
            case 2:((unsigned char *)p)[0x7b]=1;break; case 3:p[26]=900;break;
            case 4:((unsigned char *)p)[0x77]=1;break; case 5:address(p+14,RAM);p[2]=1;break;
            default:p[22]=1; }
        CHECK(run(&f,1,p,sizeof p)==5 && !f.maps && !f.sends); finish(&f);
    }
}
static void multi_wire(unsigned p[198],int count)
{
    memset(p,0,792); memcpy((char *)p+0x280,&count,4);
    unsigned common[36]; blit_wire(common); memcpy((char *)p+0x288,common,sizeof common);
    for(unsigned i=0;i<20;i++) {
        unsigned *r=p+i*8; r[0]=i%4; r[1]=i/4; r[2]=r[3]=1;
        r[4]=i%4; r[5]=i/4; r[6]=r[7]=1;
    }
}
static void test_multi(void)
{
    struct fixture f; unsigned p[198];
    for(int count=1;count<=20;count+=19) {
        init(&f); multi_wire(p,count);
        for(unsigned i=0;i<40;i++) f.pixels[0x1000+i]=(unsigned char)(i+3);
        CHECK(!run(&f,7,p,sizeof p));
        CHECK(f.sends==1 && !f.callbacks && f.maps==count*2 && f.unmaps==count*2);
        CHECK(!memcmp(f.pixels,f.pixels+0x1000,count*2)); finish(&f);
    }
    init(&f); multi_wire(p,20);
    f.pixels[0x1000]=0x1f; f.pixels[0x1001]=0xab;
    f.expected_sequence=0x1234; f.expected_argument=0x123456789abcdef0ULL;
    setcb(p,0x308,(uintptr_t)callback,f.expected_argument);
    CHECK(!run(&f,7,p,sizeof p) && f.callbacks==1 && f.sends==1 && f.trace==2); finish(&f);
    for(unsigned which=0;which<8;which++) {
        init(&f); multi_wire(p,20);
        if(which<3) { int n=which==0?-1:which==1?0:21; memcpy((char *)p+0x280,&n,4); }
        else if(which==3) p[19*8]=4;
        else if(which==4) p[19*8+6]=2;
        else if(which==5) f.fail_map=40;
        else if(which==6) f.short_map=40;
        else ((unsigned char *)p)[0x288+0x70]=3;
        CHECK(run(&f,7,p,sizeof p)==5 && !f.sends && !f.callbacks && !f.active);
        for(size_t i=0;i<sizeof f.pixels;i++) CHECK(f.pixels[i]==0x5a);
        CHECK(f.unmaps==f.maps-(which==5)); finish(&f);
    }
    init(&f); multi_wire(p,1); f.fail_unmap=1;
    CHECK(run(&f,7,p,sizeof p)==5 && !f.sends && f.b.error.reason); finish(&f);
}
static void frames_wire(unsigned p[60],unsigned count)
{
    memset(p,0,240); address(p,RAM); p[2]=8;
    uint16_t n=(uint16_t)count; memcpy((char *)p+0xe,&n,2);
    for(unsigned i=0;i<8;i++) { unsigned *r=p+4+i*7; r[0]=1; r[1]=r[2]=1; r[3]=r[4]=6; r[5]=0xff12bcab; }
}
static void test_frames(void)
{
    struct fixture f; unsigned p[60],flush[6]={0}; init(&f); frames_wire(p,8); p[4+7]=2;
    CHECK(!run(&f,3,p,sizeof p) && !f.sends && !f.callbacks && f.maps==32);
    CHECK(f.pixels[(1*8+1)*2]==0x1f && f.pixels[(1*8+1)*2+1]==0xab);
    CHECK(f.pixels[(3*8+3)*2]==0x5a && f.pixels[0]==0x5a);
    CHECK(!run(&f,4,flush,sizeof flush) && f.sends==1); finish(&f);
    for(unsigned which=0;which<5;which++) {
        init(&f); frames_wire(p,8);
        if(which<3) { uint16_t value=which==0?9:which==1?0:1; memcpy((char *)p+(which==2?0xc:0xe),&value,2); }
        else if(which==3) p[4+7*7]=3;
        else p[4+7*7+3]=1;
        CHECK(run(&f,3,p,sizeof p)==5 && !f.maps && !f.sends);
        CHECK(run(&f,4,flush,sizeof flush)==5 && !f.sends);
        for(size_t i=0;i<128;i++) CHECK(f.pixels[i]==0x5a);
        finish(&f);
    }
}
struct lz_fixture { struct a7m5_lz_image image; int locks,unlocks; };
static int lz_lock(void *p,struct a7m5_lz_image *out) { struct lz_fixture *f=p; f->locks++; *out=f->image; return 0; }
static int lz_unlock(void *p) { ((struct lz_fixture *)p)->unlocks++; return 0; }
static void test_lz(void)
{
    for(unsigned format=1;format<=8;format++) {
        if(format!=1 && format!=7 && format!=8) continue;
        unsigned bpp=format==1?4:format==7?2:1,n=16*bpp;
        unsigned char input[68]={0x0f,0,0,0},output[80]; input[2]=(unsigned char)n;
        for(unsigned i=0;i<n;i++) input[4+i]=(unsigned char)(i+1);
        for(unsigned which=0;which<9;which++) {
            memset(output,0xa5,sizeof output);
            struct a7m5_lz_view v={input,n+4,n+4,format,3,1};
            struct lz_fixture f={{output,n,n,3,1},0,0};
            struct a7m5_lz_io io={&f,lz_lock,lz_unlock};
            if(which==1) v.input_capacity--;
            if(which==2) f.image.capacity--;
            if(which==3) f.image.stride--;
            if(which==4) f.image.width=2;
            if(which==5) v.format=9;
            if(which==6) v.width=0;
            if(which==7) v.width=v.height=8192;
            if(which==8) v.input_size--;
            const char *reason=0;
            int rc=a7m5_ui_lz_decode(&v,&io,&reason);
            CHECK((which==0 && !rc && !reason) || (which!=0 && rc==5 && reason));
            CHECK(f.locks==f.unlocks);
            CHECK(f.locks==(which==0 || which==2 || which==3 || which==4));
            if(!which) { CHECK(!memcmp(input+4,output,n)); CHECK(output[n]==0xa5 && f.locks==1); }
            else { for(unsigned i=0;i<sizeof output;i++) CHECK(output[i]==0xa5); }
        }
    }
    /* Backreference overlap and malformed immutable-input prevalidation. */
    const unsigned char input[]={0xf0,6,'x',0xc0,1,0,0}; unsigned char out[16]={0};
    struct a7m5_lz_view v={input,sizeof input,sizeof input,8,1,1};
    struct lz_fixture f={{out,16,16,1,1},0,0}; struct a7m5_lz_io io={&f,lz_lock,lz_unlock}; const char *reason;
    CHECK(!a7m5_ui_lz_decode(&v,&io,&reason));
    for(unsigned i=0;i<16;i++) CHECK(out[i]=='x');
}
static void test_patch(void)
{
    void *p=mmap(0,8192,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0); CHECK(p!=MAP_FAILED);
    struct ui_patch words[9];
    for(unsigned i=0;i<9;i++) { uintptr_t *slot=(uintptr_t *)((char *)p+(i==8?4096:i*8)); *slot=i+10; words[i]=(struct ui_patch){slot,i+10,i+100}; }
    CHECK(!mprotect((char *)p+4096,4096,PROT_READ));
    words[8].original++;
    CHECK(ui_patch_words(words,9,0)==5 && *words[0].slot==10 && !ui_memory((char *)p+4096,8,PROT_WRITE));
    words[8].original--;
    CHECK(!ui_patch_words(words,9,0));
    for(unsigned i=0;i<9;i++) CHECK(*words[i].slot==words[i].replacement);
    CHECK(!ui_memory((char *)p+4096,8,PROT_WRITE));
    CHECK(!ui_patch_words(words,9,1));
    for(unsigned i=0;i<9;i++) CHECK(*words[i].slot==words[i].original);
    CHECK(!ui_memory((char *)p+4096,8,PROT_WRITE)); CHECK(!munmap(p,8192));
}
static int queue_complete(void *opaque,uint32_t source,const void *status,size_t bytes)
{
    struct fixture *f=opaque; unlocked(f);
    CHECK(source==0x80826148 && bytes==4 && !*(const int32_t *)status);
    CHECK(f->maps==1 && f->unmaps==1 && f->pixels[0]==0x1f && f->pixels[1]==0xab);
    f->sends++; return 1;
}
static void test_original_draw_queue(void)
{
    struct fixture f; init(&f);
    unsigned char guarded[16+0x318+2],before[16+0x318];
    unsigned char *wire=guarded+1;
    struct a7m5_ui_draw draw;
    unsigned header[4]={0,7,0,0},fill[14];
    memset(guarded,0xa5,sizeof guarded); fill_wire(fill); ((unsigned char *)fill)[0x26]=1;
    memcpy(wire,header,16); memcpy(wire+16,fill,sizeof fill); memcpy(before,wire,72);
    CHECK(!a7m5_ui_decode_draw(A7M5_UI_DRAW_QUEUE,A7M5_UI_DRAW_QUEUE,wire,72,&draw));
    CHECK(draw.operation==0 && draw.sequence==7 && !draw.source && draw.bytes==56 && draw.parameters==wire+16);
    CHECK(!a7m5_ui_submit(&f.b,draw.operation,0,0,draw.sequence,draw.source,draw.parameters,draw.bytes));
    CHECK(f.maps==1 && f.unmaps==1 && !f.sends && f.pixels[0]==0x1f && f.pixels[1]==0xab);
    CHECK(!memcmp(wire,before,72) && guarded[0]==0xa5 && guarded[sizeof guarded-1]==0xa5);
    CHECK(!a7m5_ui_decode_draw(A7M5_UI_DRAW_QUEUE+1,A7M5_UI_DRAW_QUEUE+1,wire,72,&draw));
    CHECK(draw.operation==0 && draw.parameters==wire+16);
    CHECK(a7m5_ui_decode_draw(A7M5_UI_DRAW_QUEUE+2,A7M5_UI_DRAW_QUEUE+2,wire,72,&draw)==5);
    header[2]=A7M5_UI_DRAW_QUEUE+1; memcpy(wire,header,16);
    CHECK(a7m5_ui_decode_draw(A7M5_UI_DRAW_QUEUE+1,A7M5_UI_DRAW_QUEUE+1,wire,72,&draw)==5);
    header[2]=0;
    header[0]=4; header[1]=8; header[2]=0x80826148;
    memcpy(wire,header,16); memset(wire+16,0,24); f.b.io.send_draw_comp=queue_complete;
    CHECK(!a7m5_ui_decode_draw(A7M5_UI_DRAW_QUEUE,A7M5_UI_DRAW_QUEUE,wire,40,&draw));
    CHECK(!a7m5_ui_submit(&f.b,draw.operation,0,0,draw.sequence,draw.source,draw.parameters,draw.bytes));
    CHECK(f.sends==1 && !f.b.error.reason);
    static const unsigned operations[]={0,1,2,3,4,7};
    static const unsigned sizes[]={56,144,144,240,24,792};
    for(unsigned i=0;i<6;i++) {
        header[0]=operations[i]; header[2]=0;
        memcpy(wire,header,16); memset(wire+16,0,sizes[i]);
        CHECK(!a7m5_ui_decode_draw(A7M5_UI_DRAW_QUEUE,A7M5_UI_DRAW_QUEUE,wire,16+sizes[i],&draw));
        CHECK(draw.operation==operations[i] && draw.bytes==sizes[i]);
        CHECK(a7m5_ui_decode_draw(A7M5_UI_DRAW_QUEUE,A7M5_UI_DRAW_QUEUE,wire,15+sizes[i],&draw)==5);
    }
    unsigned char work[48]={6};
    uint64_t work_base=0x2e00003c0ULL,work_span=640*480*2;
    unsigned work_geometry[4]={640,480,640,0x7f};
    memcpy(work+8,&work_base,8);memcpy(work+24,work_geometry,16);memcpy(work+40,&work_span,8);
    CHECK(!a7m5_ui_decode_draw(A7M5_UI_DRAW_QUEUE,A7M5_UI_DRAW_QUEUE,work,48,&draw));
    CHECK(draw.operation==6 && !draw.source && !draw.sequence && draw.parameters==work+8 && draw.bytes==40);
    CHECK(!a7m5_ui_decode_draw(A7M5_UI_DRAW_QUEUE+1,A7M5_UI_DRAW_QUEUE+1,work,48,&draw));
    for(unsigned fault=0;fault<9;fault++) {
        unsigned char broken[48];memcpy(broken,work,48);
        switch(fault) {
        case 0:broken[4]=1;break;case 1:memset(broken+8,0,8);break;
        case 2:broken[16]=1;break;case 3:memset(broken+24,0,4);break;
        case 4:memset(broken+28,0,4);break;case 5:memset(broken+32,0,4);break;
        case 6:broken[40]=1;break;case 7:memset(broken+8,255,8);break;
        case 8:broken[27]=1;break;
        }
        CHECK(a7m5_ui_decode_draw(A7M5_UI_DRAW_QUEUE,A7M5_UI_DRAW_QUEUE,broken,48,&draw)==5);
    }
    CHECK(a7m5_ui_decode_draw(A7M5_UI_DRAW_QUEUE,A7M5_UI_DRAW_QUEUE,work,47,&draw)==5);
    for(unsigned fault=0;fault<14;fault++) {
        header[0]=0; header[2]=0; header[3]=0; memcpy(wire,header,16); memcpy(wire+16,fill,56);
        uint32_t queue=A7M5_UI_DRAW_QUEUE,source=queue;
        size_t bytes=72;
        switch(fault) {
        case 0:queue++;break; case 1:source++;break;
        case 2:header[0]=5;break; case 3:header[0]=6;break; case 4:header[0]=8;break;
        case 5:header[3]=1;break; case 6:header[2]=0x80020002;break;
        case 7:header[2]=A7M5_UI_DRAW_QUEUE;break; case 8:header[2]=0x80820000;break;
        case 9:header[2]=0x80828001;break; case 10:bytes=0;break;
        case 11:bytes=15;break; case 12:bytes=71;break; case 13:bytes=A7M5_UI_DRAW_MAX+1;break;
        }
        memcpy(wire,header,16);
        unsigned char unchanged[sizeof draw]; memcpy(unchanged,&draw,sizeof draw);
        CHECK(a7m5_ui_decode_draw(queue,source,wire,bytes,&draw)==5);
        CHECK(!memcmp(&draw,unchanged,sizeof draw) && f.maps==1 && f.sends==1);
    }
    CHECK(a7m5_ui_decode_draw(A7M5_UI_DRAW_QUEUE,A7M5_UI_DRAW_QUEUE,NULL,72,&draw)==5);
    CHECK(a7m5_ui_decode_draw(A7M5_UI_DRAW_QUEUE,A7M5_UI_DRAW_QUEUE,wire,72,NULL)==5);
    CHECK(a7m5_ui_start_queue(NULL)==5 && a7m5_ui_start_queue("guessed-ready")==5);
    CHECK(a7m5_ui_start_queue(A7M5_UI_QUEUE_PROFILE)==5);
    CHECK(a7m5_ui_start_queue(A7M5_UI_PANEL_PROFILE)==5);
    CHECK(a7m5_ui_start_queue(A7M5_UI_DUAL_PROFILE)==5);
    finish(&f);
}
int main(void)
{
    test_original_draw_queue(); test_profile(); test_fill_callback(); test_reject(); test_blit_stretch_glyph(); test_multi(); test_frames(); test_lz(); test_patch();
    printf("A7M5_UI_HOST_PASS assertions=%u\n",checks); return 0;
}
