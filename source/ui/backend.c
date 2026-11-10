#include "backend.h"
#include "gpe-sprite.h"
#include <limits.h>
#include <string.h>

int gpe_uniform_fill(unsigned char *, size_t, const unsigned int *);
_Static_assert(sizeof(unsigned int)==4 && sizeof(unsigned long)==8, "LP64 raster ABI");
_Static_assert(sizeof(struct a7m5_ui_callback)==16 && offsetof(struct a7m5_ui_callback,argument)==8,
               "original callback payload");
static int contains(const struct a7m5_ui_range *r, size_t count, uint64_t address, size_t size)
{
    if (!size || address > UINT64_MAX-size) return 0;
    for (size_t i=0;i<count;i++)
        if (address>=r[i].begin && address<r[i].end && size<=r[i].end-address) return 1;
    return 0;
}
int a7m5_ui_physical_ok(const struct a7m5_ui_backend *b, uint64_t address, size_t size)
{
    return b && size<=A7M5_UI_MAX_SPAN && contains(b->ram,b->ram_count,address,size) &&
        contains(b->dmm,b->dmm_count,address,size);
}
static int ranges_valid(const struct a7m5_ui_range *r,size_t count)
{
    if (!r || !count || count>A7M5_UI_MAX_RANGES) return 0;
    for(size_t i=0;i<count;i++) {
        if(!r[i].begin || r[i].begin>=r[i].end || ((r[i].begin|r[i].end)&4095)) return 0;
        for(size_t j=0;j<i;j++) if(r[i].begin<r[j].end && r[j].begin<r[i].end) return 0;
    }
    return 1;
}
int a7m5_ui_backend_init(struct a7m5_ui_backend *b,const struct a7m5_ui_profile *p,const struct a7m5_ui_io *io)
{
    if(!b || !p || !io || !io->map || !io->unmap || !io->send_draw_comp ||
       !ranges_valid(p->ram,p->ram_count) || !ranges_valid(p->dmm,p->dmm_count) ||
       p->callback_count>A7M5_UI_MAX_CALLBACKS || (p->callback_count && !p->callbacks)) return 5;
    for(size_t i=0;i<p->dmm_count;i++)
        if(!contains(p->ram,p->ram_count,p->dmm[i].begin,p->dmm[i].end-p->dmm[i].begin)) return 5;
    for(size_t i=0;i<p->callback_count;i++) if(!p->callbacks[i]) return 5;
    memset(b,0,sizeof *b);
    if(pthread_mutex_init(&b->mutex,0)) return 5;
    memcpy(b->ram,p->ram,p->ram_count*sizeof *p->ram);
    memcpy(b->dmm,p->dmm,p->dmm_count*sizeof *p->dmm);
    if(p->callback_count) memcpy(b->callbacks,p->callbacks,p->callback_count*sizeof *p->callbacks);
    b->ram_count=p->ram_count; b->dmm_count=p->dmm_count; b->callback_count=p->callback_count;
    b->io=*io; b->initialized=1;
    return 0;
}
int a7m5_ui_backend_destroy(struct a7m5_ui_backend *b)
{
    if(!b || !b->initialized || pthread_mutex_destroy(&b->mutex)) return 5;
    b->initialized=0; return 0;
}
static uint64_t get64(const void *p) { uint64_t v; memcpy(&v,p,8); return v; }
static uint16_t get16(const void *p) { uint16_t v; memcpy(&v,p,2); return v; }
static int callback_ok(const struct a7m5_ui_backend *b,uintptr_t fn)
{
    if(!fn) return 1;
    for(size_t i=0;i<b->callback_count;i++) if(b->callbacks[i]==fn) return 1;
    return 0;
}
static void failure(struct a7m5_ui_backend *b,unsigned op,uint32_t seq,uint32_t source,
                    unsigned item,const char *reason,const void *p,size_t bytes)
{
    if(b->error.reason) return;
    b->error.operation=op; b->error.sequence=seq; b->error.source=source;
    b->error.item=item; b->error.reason=reason;
    b->error.bytes=p ? (bytes<sizeof b->error.parameters?bytes:sizeof b->error.parameters):0;
    if(b->error.bytes) memcpy(b->error.parameters,p,b->error.bytes);
}
struct draw_plan {
    struct gpe_sprite_plan sprite;
    unsigned int fill[14];
    int kind; /* 0 fill, 1 copy, 2 sprite */
};
static int plan_fill(struct draw_plan *d,const unsigned int *p)
{
    const unsigned char *raw=(const void *)p;
    if(p[7]>1 || raw[0x24]>1 || (p[7] && raw[0x24]) ||
       (!raw[0x24] && raw[0x25]!=255) || !p[4] || !p[5] ||
       p[2]>16383 || p[3]>16383 || p[4]>8192 || p[5]>8192 ||
       !p[6] || p[6]>16384 || p[2]>p[6] || p[4]>p[6]-p[2]) return 5;
    d->kind=0; memcpy(d->fill,p,sizeof d->fill);
    struct gpe_copy_plan *m=&d->sprite.memory;
    m->destination=get64(p);
    m->destination_span=((size_t)(p[3]+p[5]-1)*p[6]+p[2]+p[4])*(p[7]?4:2);
    return m->destination_span>A7M5_UI_MAX_SPAN ? 5:0;
}
static int plan_blit(struct draw_plan *d,const unsigned int *p)
{
    if(!gpe_plan_copy(p,&d->sprite.memory)) { d->kind=1; return 0; }
    const unsigned char *raw=(const void *)p;
    if(!raw[0x70] && !raw[0x74] && !raw[0x75] && p[4]==p[18] && p[5]==p[19]) return 5;
    /* shortcut: nearest, unrotated RGBA4444/A8 only; extend with verified transform vectors. */
    if(gpe_plan_sprite(p,&d->sprite)) return 5;
    d->kind=2; return 0;
}
static int map_one(struct a7m5_ui_backend *b,uint64_t address,size_t size,int write,struct a7m5_ui_map *m)
{
    if(!size) return 0;
    if(b->io.map(b->io.user,address,size,write,m)) return 5;
    if(!m->data || m->capacity<size) return 5;
    return 0;
}
int a7m5_ui_submit(struct a7m5_ui_backend *b,unsigned op,int gpe,int core,
                  uint32_t seq,uint32_t source,const void *parameters,size_t bytes)
{
    if(!b || !b->initialized || pthread_mutex_lock(&b->mutex)) return 5;
    unsigned int wire[0x318/4]={0};
    struct draw_plan plans[32]={0};
    struct a7m5_ui_map dst[32]={0},src[32]={0};
    const char *reason=0;
    unsigned count=0,item=0;
    size_t expected=op==0?0x38:op==1||op==2?0x90:op==3?0xf0:op==4?0x18:op==7?0x318:0;
    uintptr_t callback=0; uint64_t argument=0;
    int complete=0,result=5,copied=0;
    if(b->error.reason) { pthread_mutex_unlock(&b->mutex); return 5; }
    if(!expected || !parameters || bytes!=expected || gpe || core) { reason="worker-abi-or-size"; goto done; }
    memcpy(wire,parameters,bytes); copied=1;
    const unsigned char *raw=(const void *)wire;
    if(op!=A7M5_UI_FRAMES) {
        size_t cb=op==0?0x28:op==4?8:op==7?0x308:0x80;
        size_t async=op==0?0x26:op==4?0:op==7?0x302:0x7a;
        callback=get64(raw+cb); argument=get64(raw+cb+8);
        if(raw[async]>1 || !callback_ok(b,callback) || (raw[async] && !callback && source)) {
            reason="unsupported-callback-or-completion-mode"; goto done;
        }
        complete=!raw[async] || callback;
    }
    if(op==A7M5_UI_FILL) {
        count=1;
        if(plan_fill(plans,wire)) { reason="fill-mode-format-or-geometry"; goto done; }
    } else if(op==A7M5_UI_BLIT || op==A7M5_UI_STRETCH) {
        count=1;
        if(plan_blit(plans,wire)) { reason="blit-mode-format-or-geometry"; goto done; }
    } else if(op==A7M5_UI_MULTI) {
        int32_t n; memcpy(&n,raw+0x280,4);
        if(n<1 || n>20) { reason="multi-count-outside-1-20"; goto done; }
        count=(unsigned)n;
        for(item=0;item<count;item++) {
            unsigned int p[36]; memcpy(p,raw+0x288,sizeof p);
            const unsigned int *r=wire+item*8;
            /* c3bc consumes destination x/y/width and source x/y/width/height. */
            if(!r[2] || !r[3] || r[2]!=r[6] || r[3]!=r[7]) { reason="multi-rectangle-size"; goto done; }
            p[2]=r[0]; p[3]=r[1]; p[4]=r[2]; p[5]=r[3];
            memcpy(p+16,r+4,16);
            if(plan_blit(plans+item,p)) { reason="multi-item-mode-format-or-geometry"; goto done; }
        }
    } else if(op==A7M5_UI_FRAMES) {
        unsigned n=get16(raw+0xe);
        if(n<1 || n>8 || get16(raw+0xc)!=0) { reason="frames-count-or-format"; goto done; }
        for(item=0;item<n;item++) {
            const unsigned int *r=wire+4+item*7;
            if((r[0]!=1 && r[0]!=2) || r[3]<2 || r[4]<2 || r[3]>8192 || r[4]>8192 ||
               r[1]>16383 || r[2]>16383) { reason="frames-style-or-geometry"; goto done; }
            for(unsigned edge=0;edge<4;edge++) {
                unsigned int p[14]={0}; memcpy(p,wire,8);
                p[2]=r[1]+(edge==1?r[3]-2:0); p[3]=r[2]+(edge==3?r[4]-2:0);
                p[4]=edge<2?2:r[3]; p[5]=edge<2?r[4]:2;
                p[6]=wire[2]; p[8]=r[5]; p[9]=0xff00;
                if(plan_fill(plans+count,p)) { reason="frames-edge-geometry"; goto done; }
                count++;
            }
        }
    }
    /* Validate every plan, then acquire every map, before the first pixel write. */
    for(item=0;item<count;item++) {
        const struct gpe_copy_plan *m=&plans[item].sprite.memory;
        if((m->destination_span && !a7m5_ui_physical_ok(b,m->destination,m->destination_span)) ||
           (m->source_span && !a7m5_ui_physical_ok(b,m->source,m->source_span))) {
            reason="physical-payload-outside-profile"; goto done;
        }
    }
    for(item=0;item<count;item++) {
        const struct gpe_copy_plan *m=&plans[item].sprite.memory;
        if(map_one(b,m->destination,m->destination_span,1,dst+item) ||
           map_one(b,m->source,m->source_span,0,src+item)) { reason="map-or-capacity"; goto done; }
    }
    for(item=0;item<count;item++) {
        const struct draw_plan *d=plans+item;
        const struct gpe_copy_plan *m=&d->sprite.memory;
        if(!m->destination_span) continue; /* validated empty clip */
        int rc=d->kind==0 ? (d->fill[7] ? gpe_uniform_fill(dst[item].data,dst[item].capacity,d->fill) :
                            gpe_fill_rgba4444(dst[item].data,dst[item].capacity,d->fill)) :
               d->kind==1 ? gpe_copy_rows(dst[item].data,dst[item].capacity,src[item].data,src[item].capacity,m) :
                            gpe_draw_sprite(dst[item].data,dst[item].capacity,src[item].data,src[item].capacity,&d->sprite);
        if(rc) { reason="raster-write-failed"; goto done; }
    }
    result=0;
done:
    for(unsigned i=0;i<32;i++) {
        if(src[i].data && b->io.unmap(b->io.user,src+i)) { result=5; reason="source-unmap"; }
        if(dst[i].data && b->io.unmap(b->io.user,dst+i)) { result=5; reason="destination-unmap"; }
    }
    if(result) failure(b,op,seq,source,item,reason?reason:"raster-rejected",copied?wire:parameters,bytes);
    if(pthread_mutex_unlock(&b->mutex)) return 5;
    if(result) return 5;
    /* Original b66c: release all maps/locks, callback(payload16), then SendDrawComp(status32). */
    if(complete && callback) {
        struct a7m5_ui_callback info={seq,0,argument};
        ((void (*)(const void *))callback)(&info);
    }
    if(complete && source) {
        int32_t status=0;
        if(!b->io.send_draw_comp(b->io.user,source,&status,sizeof status)) {
            if(!pthread_mutex_lock(&b->mutex)) {
                failure(b,op,seq,source,item,"SendDrawComp-returned-false",wire,bytes);
                pthread_mutex_unlock(&b->mutex);
            }
            return 5;
        }
    }
    return 0;
}
