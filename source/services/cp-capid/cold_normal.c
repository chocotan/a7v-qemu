/* SPDX-License-Identifier: GPL-2.0-only */
#include "core.h"

static const cp_u32 cold_words[9]={2,1,2,0,1,0,0,0,0};
static const unsigned char reset_wire[12]={5,0,0x3e,0x40,0,0,0,0,0,0,0,0};
static const unsigned char notice_wire[12]={6,0,0xa3,0x20,0,0,0,0,0,0,0,0};

int cp_cold_parameters_valid(const char *profile,const cp_u32 *words,unsigned count)
{
    if (!profile) return 0;
    if (!strcmp(profile,CP_COLD_DISABLED)) return count==0;
    return !strcmp(profile,CP_COLD_PROFILE) && words && count==9 &&
        !memcmp(words,cold_words,sizeof cold_words);
}

int cp_cold_create(struct cp_state *s,const char *profile,const cp_u32 *words,unsigned count)
{
    struct cp_cold_normal *m;
    if (!s || !cp_cold_parameters_valid(profile,words,count) || s->cold.enabled ||
        s->requests || s->pending) return CP_BAD;
    if (!strcmp(profile,CP_COLD_DISABLED)) return 0;
    if (s->phase!=CP_BOUND || !s->instance_generation || !s->lease.generation) return CP_BAD;
    m=&s->cold;
    memset(m,0,sizeof(*m));
    m->enabled=1; m->eligible=1;
    m->generation=s->lease.generation; m->instance=s->instance_generation;
    memcpy(m->boot_words,words,sizeof m->boot_words);
    memcpy(m->reset_wire,reset_wire,sizeof reset_wire);
    memcpy(m->notification_wire,notice_wire,sizeof notice_wire);
    m->reset_alloc_rc=m->notification_alloc_rc=m->send_rc=m->cleanup_rc=CP_NOT_CALLED;
    return 0;
}

static int prepare(const struct cp_ops *o,void *c,cp_u32 qid,const unsigned char *wire,
                   cp_u64 *pointer,unsigned *owner,int *allocated)
{
    void *body=NULL;
    cp_u32 source=0;
    int bytes=0,rc;
    *allocated=o->allocate(c,qid,&body,12);
    *pointer=(cp_u64)(unsigned long)body;
    if (body) *owner=CP_OWNER_PROVIDER;
    if (*allocated) return *allocated;
    if (!body) return CP_BAD;
    memcpy(body,wire,12); o->source(c,body,CP_COLD_SOURCE);
    rc=o->message_info(c,body,&source,&bytes);
    if (rc) return rc;
    return source==CP_COLD_SOURCE && bytes==12 && !memcmp(body,wire,12) ? 0 : CP_BAD;
}

int cp_cold_after_cap_enable(struct cp_state *s,const struct cp_actor *a,const struct cp_ops *o,void *c)
{
    struct cp_cold_normal *m;
    struct cp_queue queue;
    int rc;
    if (!s) return CP_BAD;
    m=&s->cold;
    if (!m->enabled) return 0;
    if (!o || !o->allocate || !o->source || !o->message_info || !o->send ||
        !o->release || !o->queue || !o->interrupted || !m->eligible || m->stage>1 ||
        m->generation!=s->lease.generation || m->instance!=s->instance_generation ||
        memcmp(m->boot_words,cold_words,sizeof cold_words) ||
        memcmp(m->reset_wire,reset_wire,sizeof reset_wire) ||
        memcmp(m->notification_wire,notice_wire,sizeof notice_wire) || !s->owner_bound ||
        !cp_actor_equal(&s->owner,a) || s->phase!=CP_ENABLED || s->pending ||
        !s->lease_published || s->quarantined) return CP_BAD;
    if (m->quarantined) return m->error ? m->error : CP_QUARANTINED;
    if (m->attempted) return m->pending ? CP_BUSY : m->error;
    m->attempted=1; m->pending=1; m->actor=a->leader_cookie;
    memset(&queue,0,sizeof queue);
    rc=o->queue(c,CP_COLD_DESTINATION,&queue);
    if (!rc && (queue.broadcast || queue.sync_callback)) rc=CP_BAD;
    if (rc) goto failed;
    if (o->interrupted(c)) { rc=CP_QUARANTINED; goto failed; }
    rc=prepare(o,c,CP_COLD_RESET_DESTINATION,m->reset_wire,&m->reset_pointer,
               &m->reset_owner,&m->reset_alloc_rc);
    if (rc) goto failed;
    /* Explicit virtual single-slot queue: retain this real allocation, never ACK completion. */
    m->reset_queued=1; m->transitions++;
    rc=prepare(o,c,CP_COLD_DESTINATION,m->notification_wire,&m->notification_pointer,
               &m->notification_owner,&m->notification_alloc_rc);
    if (rc) goto failed;
    if (o->interrupted(c)) { rc=CP_QUARANTINED; goto failed; }
    m->send_rc=o->send(c,CP_COLD_DESTINATION,(void *)(unsigned long)m->notification_pointer);
    rc=m->send_rc;
    if (rc) goto failed;
    m->notification_owner=CP_OWNER_AP_QUEUE; m->notification_enqueued=1;
    m->notifications++; m->stage=1; m->pending=0;
    return 0;
failed:
    if (m->notification_owner==CP_OWNER_PROVIDER) {
        m->cleanup_rc=o->release(c,CP_COLD_DESTINATION,(void *)(unsigned long)m->notification_pointer);
        m->notification_owner=m->cleanup_rc ? CP_OWNER_UNCERTAIN : CP_OWNER_FREED;
        if (m->cleanup_rc) rc=m->cleanup_rc;
    }
    if (m->reset_owner==CP_OWNER_PROVIDER && !m->reset_queued) {
        m->cleanup_rc=o->release(c,CP_COLD_RESET_DESTINATION,(void *)(unsigned long)m->reset_pointer);
        m->reset_owner=m->cleanup_rc ? CP_OWNER_UNCERTAIN : CP_OWNER_FREED;
        if (m->cleanup_rc) rc=m->cleanup_rc;
    }
    m->error=rc ? rc : CP_BAD; m->quarantined=1; m->pending=0;
    return m->error;
}
