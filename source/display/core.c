#include "internal.h"
#include <stdlib.h>
#include <string.h>

struct display_ticket {
    struct display_ticket *next;
    unsigned references, state; /* 0 prepared, 1 bound, 2 transferred, 3 retired */
    int send_status, receiver_freed; /* send_status: 0 pending, 1 success, -1 failure */
    uintptr_t owner, allocation, dataflow;
    uint64_t epoch, registration;
    struct fc_update record;
    struct fc_pixels frame;
    unsigned char *pixels;
};
static int contains(const struct a7m5_ui_range *r,size_t n,uint64_t a,uint64_t bytes)
{
    if(!bytes || a>UINT64_MAX-bytes) return 0;
    for(size_t i=0;i<n;i++) if(a>=r[i].begin && a<r[i].end && bytes<=r[i].end-a) return 1;
    return 0;
}
static int ranges(const struct a7m5_ui_range *r,size_t n)
{
    if(!r || !n || n>A7M5_UI_MAX_RANGES) return 0;
    for(size_t i=0;i<n;i++) {
        if(!r[i].begin || r[i].begin>=r[i].end || ((r[i].begin|r[i].end)&4095)) return 0;
        for(size_t j=0;j<i;j++) if(r[i].begin<r[j].end && r[j].begin<r[i].end) return 0;
    }
    return 1;
}
static void fault(struct display_core *c,const char *why)
{
    c->stats.rejected++;
    if(!c->stats.failure) c->stats.failure=why;
    pthread_cond_broadcast(&c->changed);
}
void display_fault(struct display_core *c,const char *why)
{
    pthread_mutex_lock(&c->mutex); fault(c,why); pthread_mutex_unlock(&c->mutex);
}
static void drop(struct display_core *c,struct display_ticket *t)
{
    if(!--t->references) { free(t->pixels); free(t); c->stats.outstanding--; }
}
void display_drop(struct display_core *c,struct display_ticket *t)
{
    if(!t) return;
    pthread_mutex_lock(&c->mutex); drop(c,t); pthread_mutex_unlock(&c->mutex);
}
int display_core_init(struct display_core *c,const struct a7m5_display_profile *p,const struct display_io *io)
{
    if(!c || !p || !io || !io->map || !io->unmap || !io->done ||
       (p->mode!=A7M5_DISPLAY_OBSERVER && p->mode!=A7M5_DISPLAY_FUNCTIONAL_LCD) ||
       !ranges(p->ram,p->ram_count) || !ranges(p->dmm,p->dmm_count) ||
       !ranges(&p->lcd,1) || p->lcd.end-p->lcd.begin<12288 ||
       !contains(p->ram,p->ram_count,p->lcd.begin,p->lcd.end-p->lcd.begin)) return 5;
    for(size_t i=0;i<p->dmm_count;i++) {
        if(!contains(p->ram,p->ram_count,p->dmm[i].begin,p->dmm[i].end-p->dmm[i].begin) ||
           (p->lcd.begin<p->dmm[i].end && p->dmm[i].begin<p->lcd.end)) return 5;
    }
    memset(c,0,sizeof *c);
    if(pthread_mutex_init(&c->mutex,0)) return 5;
    if(pthread_mutex_init(&c->lcd_mutex,0)) { pthread_mutex_destroy(&c->mutex); return 5; }
    if(pthread_cond_init(&c->changed,0)) { pthread_mutex_destroy(&c->lcd_mutex); pthread_mutex_destroy(&c->mutex); return 5; }
    c->io=*io; c->lcd=p->lcd; c->slot_bytes=((p->lcd.end-p->lcd.begin-4096)/2)&~4095ULL;
    if(c->slot_bytes>A7M5_UI_MAX_SPAN) c->slot_bytes=A7M5_UI_MAX_SPAN;
    c->ram_count=p->ram_count; c->dmm_count=p->dmm_count;
    memcpy(c->ram,p->ram,p->ram_count*sizeof *p->ram); memcpy(c->dmm,p->dmm,p->dmm_count*sizeof *p->dmm);
    c->initialized=1; return 0;
}
int display_core_destroy(struct display_core *c)
{
    if(!c || !c->initialized || c->stats.outstanding || c->waiting) return 5;
    size_t left=0;
    for(size_t i=0;i<c->retained_count;i++) if(c->io.unmap(c->io.user,c->retained+i)) c->retained[left++]=c->retained[i];
    c->retained_count=left;
    if(left) return 6;
    if(pthread_cond_destroy(&c->changed) || pthread_mutex_destroy(&c->lcd_mutex) || pthread_mutex_destroy(&c->mutex)) return 6;
    c->initialized=0; return 0;
}
struct display_ticket *display_prepare(struct display_core *c,uintptr_t owner,const struct fc_update *r,
                                      const struct fc_pixels *f,unsigned char *pixels)
{
    if(!c || !r || !f || !pixels) return 0;
    pthread_mutex_lock(&c->mutex);
    struct display_ticket *t=0;
    if(c->stats.failure || !owner || !f->bitmap || r->output_target!=32 || !r->width || !r->height ||
       !r->target.width || !r->target.height || f->width!=r->width || f->height!=r->height ||
       f->physical!=r->physical || f->format!=1 || f->row_pixels<f->width || f->row_pixels>32767 ||
       f->bytes!=(uint64_t)f->row_pixels*f->height*2 || f->bytes>c->slot_bytes ||
       !contains(c->dmm,c->dmm_count,f->physical,f->bytes) || c->epoch==UINT64_MAX ||
       c->stats.outstanding>=DISPLAY_MAX_TICKETS) fault(c,"prepare-identity-range-capacity-or-failure");
    else if(!(t=calloc(1,sizeof *t))) fault(c,"ticket-allocation");
    else {
        t->references=1; t->owner=owner; t->record=*r; t->frame=*f; t->pixels=pixels; t->epoch=++c->epoch;
        c->stats.prepared++; c->stats.outstanding++;
    }
    pthread_mutex_unlock(&c->mutex); return t;
}
static int body_ok(const struct display_ticket *t,const void *body,size_t bytes)
{
    if(!body || bytes!=40 || ((const unsigned char *)body)[0]!=1) return 0;
    for(size_t i=1;i<16;i++) if(((const unsigned char *)body)[i]) return 0;
    return !memcmp((const char *)body+16,&t->record,24);
}
int display_bind(struct display_core *c,struct display_ticket *t,uintptr_t allocation,
                 uint32_t destination,uint32_t source,const void *body,size_t bytes)
{
    pthread_mutex_lock(&c->mutex);
    int ok=t && !t->state && allocation && destination==DISPLAY_QUEUE && source==DISPLAY_QUEUE &&
        !c->stats.failure && body_ok(t,body,bytes);
    for(struct display_ticket *p=c->waiting;p;p=p->next) if(p->allocation==allocation) ok=0;
    if(!ok) fault(c,"send-allocation-source-body-or-epoch");
    else {
        t->allocation=allocation; t->state=1; t->references++;
        t->next=c->waiting; c->waiting=t; c->stats.bound++;
    }
    pthread_mutex_unlock(&c->mutex); return ok?0:5;
}
void display_sent(struct display_core *c,struct display_ticket *t,int status)
{
    pthread_mutex_lock(&c->mutex);
    t->send_status=status?-1:1;
    if(status) {
        fault(c,"native-send-failed");
        struct display_ticket **p=&c->waiting;
        while(*p && *p!=t) p=&(*p)->next;
        if(*p) { *p=t->next; t->next=0; drop(c,t); }
    }
    pthread_cond_broadcast(&c->changed); drop(c,t); /* sender reference, possibly last */
    pthread_mutex_unlock(&c->mutex);
}
struct display_ticket *display_transfer(struct display_core *c,uintptr_t allocation,uintptr_t dataflow,
                                       uint32_t queue,uint32_t source,const void *body,size_t bytes)
{
    pthread_mutex_lock(&c->mutex);
    struct display_ticket **p=&c->waiting,*t=0;
    while(*p && (*p)->allocation!=allocation) p=&(*p)->next;
    if(*p) {
        t=*p; *p=t->next; t->next=0;
        if(c->stats.failure || t->state!=1 || !dataflow || queue!=DISPLAY_QUEUE || source!=DISPLAY_QUEUE || !body_ok(t,body,bytes)) {
            fault(c,"receiver-allocation-copy-or-source"); drop(c,t); t=0;
        } else { t->state=2; t->dataflow=dataflow; t->registration=c->registration; c->stats.transferred++; }
    }
    pthread_mutex_unlock(&c->mutex); return t; /* map reference becomes receiver reference */
}
void display_receiver_freed(struct display_core *c,struct display_ticket *t,int status)
{
    pthread_mutex_lock(&c->mutex);
    t->receiver_freed=!status;
    if(status) fault(c,"original-receiver-free-failed");
    pthread_mutex_unlock(&c->mutex);
}
int display_register(struct display_core *c,uintptr_t processor,uintptr_t callback,uintptr_t expected)
{
    pthread_mutex_lock(&c->mutex);
    int ok=processor && callback==expected && expected && !c->stats.failure &&
        (!c->registration || !c->stats.outstanding) && c->registration!=UINT64_MAX;
    if(!ok) fault(c,"original-command2-callback-registration");
    else { c->registered_processor=processor; c->registered_callback=callback; c->registration++; }
    pthread_mutex_unlock(&c->mutex); return ok?0:5;
}
int display_consume(struct display_core *c,struct display_ticket *t,uintptr_t dataflow,uintptr_t processor,
                    uintptr_t callback,uintptr_t owner,uint32_t source,const void *body,size_t bytes)
{
    pthread_mutex_lock(&c->mutex);
    if(t) while(!t->send_status && !c->stats.failure) pthread_cond_wait(&c->changed,&c->mutex);
    int ok=t && !c->stats.failure && t->state==2 && t->receiver_freed && t->send_status==1 &&
        t->dataflow==dataflow && source==DISPLAY_QUEUE && body_ok(t,body,bytes) &&
        t->owner==owner && c->registration && t->registration==c->registration &&
        processor==c->registered_processor && callback==c->registered_callback;
    if(!ok) fault(c,"consume-unbound-expired-unregistered-or-mismatched");
    if(ok) t->state=3; /* duplicate/reentrant consumption is rejected before any IO */
    pthread_mutex_unlock(&c->mutex);
    if(!ok) return 5;
    if(display_publish(c,t->epoch,&t->frame,t->pixels)) return 5;
    pthread_mutex_lock(&c->mutex);
    ok=!c->stats.failure;
    uintptr_t completed_owner=t->owner; uint64_t epoch=t->epoch;
    free(t->pixels); t->pixels=0; /* no pixel/bitmap/resource lease survives into callback */
    pthread_mutex_unlock(&c->mutex);
    if(ok && c->io.done(c->io.user,completed_owner,epoch)) { display_fault(c,"completion-refused"); ok=0; }
    if(ok) { pthread_mutex_lock(&c->mutex); c->stats.completed++; pthread_mutex_unlock(&c->mutex); }
    return ok?0:5;
}
int display_observe(struct display_core *c,uintptr_t owner,const struct fc_update *r,
                    const struct fc_pixels *f,unsigned char *pixels)
{
    struct display_ticket *t=display_prepare(c,owner,r,f,pixels);
    if(!t) { free(pixels); return 5; }
    int rc=display_publish(c,t->epoch,f,t->pixels);
    display_drop(c,t); return rc;
}
