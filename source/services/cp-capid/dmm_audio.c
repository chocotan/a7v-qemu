/* SPDX-License-Identifier: GPL-2.0-only */
#include "core.h"

int cp_dmm_profile_valid(const char *profile)
{ return profile && (!strcmp(profile,CP_DMM_DISABLED) || !strcmp(profile,DA_MODEL)); }
static int identity_valid(const struct da_identity *id)
{
    const char expected[32]=DA_MODEL;
    return id->abi==DA_ABI && id->size==sizeof(*id) && id->instance &&
        id->physical>=DA_DDR_BEGIN && id->physical<=DA_DDR_END-DA_RESERVED &&
        !(id->physical&(DA_PAGE_BYTES-1)) && id->span_bytes==DA_RESERVED &&
        id->wire_bytes==DA_BYTES && id->owned_bytes==DA_VIEW &&
        id->slots==DA_SLOTS && id->flags==DA_ID_READY && !memcmp(id->model,expected,sizeof(expected));
}
int cp_dmm_bind(struct cp_state *s,const char *profile,const struct cp_ops *o,void *context)
{
    struct da_identity id={0}; int rc;
    if (!s || s->phase==CP_UNBOUND || s->audio.enabled || !cp_dmm_profile_valid(profile)) return CP_BAD;
    if (!strcmp(profile,CP_DMM_DISABLED)) return 0;
    if (!o || !o->dmm_identity || !o->dmm_transport) return CP_BAD;
    rc=o->dmm_identity(context,&id); if (rc) return rc;
    if (!identity_valid(&id)) return CP_BAD;
    s->audio.identity=id; s->audio.enabled=1; return 0;
}
struct bridge_guard { struct cp_state *state; const struct cp_ops *ops; void *context; };
static int bridge_interrupted(void *context)
{
    struct bridge_guard *g=context;
    return g->state->quarantined || g->ops->interrupted(g->context);
}
int cp_dmm_dispatch(struct cp_state *s,const struct cp_actor *a,struct cp_record *r,
                    void *body,int bytes,const struct cp_ops *o,void *context)
{
    struct da_actor actor={a->tgid,a->is_im,a->start_time,a->start_boottime,a->self_exec_id,a->leader_cookie,a->mm_cookie};
    struct da_identity id={0}; struct da_record audio={0};
    struct bridge_guard bridge={s,o,context}; struct da_guard guard={bridge_interrupted,&bridge}; int rc;
    if (!s->audio.enabled || !o->dmm_identity || !o->dmm_transport) return CP_BAD;
    s->pending=1;
    rc=o->dmm_identity(context,&id);
    if (!rc && (!identity_valid(&id) || memcmp(&id,&s->audio.identity,sizeof(id)))) rc=CP_BAD;
    if (rc) goto done;
    if (bridge_interrupted(&bridge)) { rc=CP_QUARANTINED; goto done; }
    rc=o->dmm_transport(context,&actor,r->synchronous,r->qid,r->source,body,bytes,&audio,&guard);
    s->audio.last=audio;
    if (!audio.sequence || audio.request_pointer!=(da_u64)(unsigned long)body ||
        audio.request_owner>DA_FREED || audio.reply_owner>DA_FREED || audio.raw_bytes>40) {
        if (!rc) rc=CP_BAD;
        goto done;
    }
    r->command=audio.raw_bytes>=2 ? audio.raw[0]|((unsigned)audio.raw[1]<<8) : 0;
    r->reply_pointer=audio.reply_pointer; r->reply_bytes=audio.allocate_rc==DA_NOT_CALLED ? 0 : 40;
    r->queue_rc=audio.queue_rc; r->allocate_rc=audio.allocate_rc; r->send_rc=audio.send_rc;
    r->request_free_rc=audio.request_free_rc; r->reply_free_rc=audio.reply_free_rc; r->rollback_rc=audio.unmap_rc;
    r->published=audio.published; r->request_owner=(enum cp_owner)audio.request_owner;
    r->reply_owner=(enum cp_owner)audio.reply_owner;
    if (r->published) s->replies++;
    if (r->request_owner==CP_OWNER_FREED) s->request_frees++;
    if (r->reply_owner==CP_OWNER_FREED) s->reply_frees++;
    if (!rc || r->published) { if (!s->owner_bound) { s->owner=*a; s->owner_bound=1; } }
    if (!rc && bridge_interrupted(&bridge)) rc=CP_QUARANTINED;
done:
    s->pending=0; return rc;
}
