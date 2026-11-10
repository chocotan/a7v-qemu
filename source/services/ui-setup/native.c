/* SPDX-License-Identifier: GPL-2.0-only */
#include "abi.h"

static int same(const void *a, const void *b, size_t n)
{
    const m5_setup_u8 *x=a,*y=b;
    size_t i;
    for (i=0;i<n;i++) if (x[i]!=y[i]) return 0;
    return 1;
}
int m5_setup_actor_equal(const struct m5_setup_actor *a,const struct m5_setup_actor *b)
{
    return a && b && a->tgid && a->leader && a->mm && a->tgid==b->tgid &&
           a->leader==b->leader && a->mm==b->mm && a->start==b->start &&
           a->boot==b->boot && a->exec==b->exec;
}
int m5_setup_bind(struct m5_setup_native *s,const struct m5_setup_actor *a,int original_im)
{
    if (!s || s->fatal || !original_im || !m5_setup_actor_equal(a,a)) return M5_SETUP_INVALID;
    if (s->bound) return m5_setup_actor_equal(&s->owner,a) ? 0:M5_SETUP_GENERATION;
    s->owner=*a; s->bound=1;
    return 0;
}
int m5_setup_backup(struct m5_setup_native *s,struct m5_setup_request *r)
{
    struct m5_ui_setup before;
    m5_setup_u8 actual=255;
    int rc;
    if (!s || !r ||
        ((unsigned long)r >= (unsigned long)s ? (unsigned long)r - (unsigned long)s < sizeof(*s) :
         (unsigned long)s - (unsigned long)r < sizeof(*r)) ||
        s->fatal || r->version!=M5_SETUP_ABI || r->reserved ||
        r->qid || r->source || r->generation!=s->setup.generation || !r->generation)
        return M5_SETUP_INVALID;
    if (r->operation==M5_SETUP_MEDIA_READ) {
        m5_setup_u8 data[32];
        rc=a7m5_ui_setup_media_chunk(&s->setup,r->generation,r->id,data,r->bytes);
        if (rc!=32) return rc;
        {
            unsigned i;
            for (i=0;i<sizeof(data);i++) r->data[i]=data[i];
        }
        r->result=rc;
        return 0;
    }
    rc=a7m5_ui_setup_object_size(&s->setup,r->generation,r->id);
    if (rc!=1) return rc;
    if (r->operation==M5_SETUP_SIZE) {
        if (r->bytes) return M5_SETUP_INVALID;
        r->result=1; return 0;
    }
    if (r->bytes!=1) return M5_SETUP_INVALID;
    if (r->operation==M5_SETUP_READ) {
        rc=a7m5_ui_setup_read(&s->setup,r->generation,r->id,&actual,1);
        if (rc!=1) return rc;
        r->data[0]=actual; r->result=1; return 0;
    }
    if (r->operation!=M5_SETUP_WRITE) return M5_SETUP_UNSUPPORTED;
    before=s->setup;
    rc=a7m5_ui_setup_write(&s->setup,r->generation,r->id,r->data,1);
    if (rc!=1) return rc;
    rc=a7m5_ui_setup_read(&s->setup,r->generation,r->id,&actual,1);
    if (rc!=1 || actual!=r->data[0]) { s->setup=before; return M5_SETUP_IO; }
    r->data[0]=actual; r->result=1; return 0;
}
int m5_setup_clock(struct m5_setup_native *s,const struct m5_setup_actor *a,
                   m5_setup_u32 qid,m5_setup_u32 source,void *body,size_t bytes,
                   const struct m5_setup_request *ticket)
{
    m5_setup_u8 *p=body;
    int rc=M5_SETUP_INVALID;
    if (!body || bytes<4) {
        if (s) s->fatal=1;
        return M5_SETUP_ROLLBACK; /* Cannot represent a native business error. */
    }
    if (s && !s->fatal && s->bound && m5_setup_actor_equal(&s->owner,a) &&
        qid==A7M5_UI_SETUP_DATE_QID && source==M5_SETUP_SOURCE && bytes==32 &&
        ticket && ticket->version==M5_SETUP_ABI && ticket->operation==M5_SETUP_CLOCK_BEGIN &&
        ticket->generation==s->setup.generation && ticket->qid==qid && ticket->source==source &&
        ticket->bytes==bytes && !ticket->id && !ticket->reserved && same(body,ticket->data,32))
        rc=a7m5_ui_setup_date_payload(&s->setup,s->setup.generation,qid,body,bytes);
    if (rc) { p[2]=0; p[3]=0xfc; } /* Original s16 -1024; never expose local enum/errno. */
    return rc;
}
