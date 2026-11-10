// SPDX-License-Identifier: GPL-2.0-only
#include "core.h"
static bf_u32 le32(const unsigned char *p)
{
    return (bf_u32)p[0] | (bf_u32)p[1]<<8 | (bf_u32)p[2]<<16 | (bf_u32)p[3]<<24;
}
static void store32(unsigned char *p, bf_u32 value)
{
    unsigned i;
    for (i=0;i<4;i++) p[i]=(unsigned char)(value>>(8*i));
}
/* Bounded handoff of boot-record-contract/bootrecord_domains.c: same domains
 * and projection; key_level is opaque u32, not a verified physical bitfield. */
bf_u32 bf_project_domains(const unsigned char *wire, size_t size, bf_u32 out[BF_WORDS])
{
    bf_u32 w[10],v[9],errors=0;
    unsigned i;
    if (!wire || size!=BF_BYTES) return ~(bf_u32)0;
    for (i=0;i<10;i++) w[i]=le32(wire+4*i);
    if (w[0]!=BF_GET) errors|=1U;
    if (!(w[1]<=13 || (w[1]>=16 && w[1]<=28) || w[1]==0xffffffffU)) errors|=1U<<1;
    if (!(w[2]==1 || w[2]==2 || w[2]==4 || w[2]==8 || w[2]==0xffffffffU)) errors|=1U<<2;
    if (w[3]<1 || w[3]>4) errors|=1U<<3;
    if (w[5]!=1 && w[5]!=2) errors|=1U<<5;
    if (w[6]>1) errors|=1U<<6;
    if (w[7]>1) errors|=1U<<7;
    if (w[8]>1) errors|=1U<<8;
    if (w[9]>2) errors|=1U<<9;
    if (errors) return errors;
    v[0]=w[1]==0xffffffffU ? 27 : w[1]>=16 ? w[1]-2 : w[1];
    v[1]=w[2]==1 ? 0 : w[2]==2 ? 1 : w[2]==4 ? 2 : w[2]==8 ? 3 : 4;
    v[2]=w[3]-1; v[3]=w[4]; v[4]=w[5]-1; v[5]=w[6];
    v[6]=w[8]; v[7]=w[9]; v[8]=1-w[7];
    if (out) memcpy(out,v,sizeof(v));
    return 0;
}
int bf_model_matches(const void *data, int bytes)
{
    return data && bytes==(int)sizeof(BF_UI_MODEL) && !memcmp(data,BF_UI_MODEL,sizeof(BF_UI_MODEL));
}
static int actor_valid(const struct bf_actor *actor)
{
    return actor && actor->tgid && actor->leader_cookie && actor->mm_cookie;
}
int bf_actor_matches(const struct bf_actor *saved, const struct bf_actor *live)
{
    return actor_valid(saved) && actor_valid(live) && saved->tgid==live->tgid &&
        saved->start_time_ns==live->start_time_ns && saved->start_boottime_ns==live->start_boottime_ns &&
        saved->leader_cookie==live->leader_cookie && saved->mm_cookie==live->mm_cookie;
}
int bf_init(struct bf_state *state, const bf_u32 *words, size_t count,
            int ui_memory_only, const char *model_tag, bf_u64 instance)
{
    unsigned char wire[BF_BYTES];
    unsigned i;
    if (!state || !words || count!=BF_WORDS || !instance ||
        !model_tag || strcmp(model_tag,BF_MODEL_TAG)) return -EINVAL;
    if (ui_memory_only!=1) return -EPERM;
    store32(wire,BF_GET);
    for (i=0;i<BF_WORDS;i++) store32(wire+4*(i+1),words[i]);
    if (bf_project_domains(wire,sizeof(wire),NULL)) return -ERANGE;
    if (state->active || state->stopping || state->quarantined) return -EBUSY;
    memset(state,0,sizeof(*state));
    memcpy(state->record,wire,sizeof(wire));
    state->instance=instance; state->active=1;
    return 0;
}
int bf_query(struct bf_state *state, bf_u64 instance, const struct bf_actor *actor,
             bf_u32 qid, bf_u32 source, void *body, size_t size)
{
    int rc=0;
    if (!state) return -EINVAL;
    state->requests++;
    state->last_actor=actor ? *actor : (struct bf_actor){0};
    state->last_source=source; state->last_qid=qid; state->last_size=size;
    state->last_raw_bytes=body ? (size<BF_BYTES ? size : BF_BYTES) : 0;
    memset(state->last_raw,0,sizeof(state->last_raw));
    if (state->last_raw_bytes) memcpy(state->last_raw,body,state->last_raw_bytes);
    state->last_command=body && size>=4 ? le32(body) : 0;
    /* The remaining 36 input bytes are diagnostics only, never parameters. */
    if (!state->active || state->stopping || state->quarantined) rc=-ESHUTDOWN;
    else if (instance!=state->instance) rc=-ESTALE;
    else if (qid!=BF_QID || source!=BF_SOURCE) rc=-EPROTO;
    else if (!body || size!=BF_BYTES) rc=-EMSGSIZE;
    else if (state->last_command!=BF_GET) rc=-EOPNOTSUPP;
    else if (!actor_valid(actor) || (state->bound && !bf_actor_matches(&state->owner,actor))) rc=-EPERM;
    else {
        if (!state->bound) { state->owner=*actor; state->bound=1; }
        memcpy(body,state->record,BF_BYTES);
        state->gets++;
    }
    if (rc) state->rejected++;
    state->last_rc=rc;
    return rc;
}
int bf_queue_available(bf_u32 queued, bf_u32 async_callbacks, bf_u32 broadcast, bf_u32 sync_callback)
{
    /* Native bit0 is broadcast configuration, not a consumer count. */
    return !queued && !async_callbacks && broadcast<=1 && !sync_callback;
}
int bf_stop_begin(struct bf_state *state, unsigned live_callbacks)
{
    if (!state || !state->active) return -ENODEV;
    if (state->quarantined) return -EIO;
    if (state->stopping || live_callbacks) return -EBUSY;
    state->stopping=1;
    return 0;
}
int bf_stop_finish(struct bf_state *state, int unregister_rc, unsigned live_callbacks)
{
    if (!state || !state->stopping) return -EINVAL;
    if (state->quarantined) return -EIO;
    if (unregister_rc || live_callbacks) {
        state->quarantined=1;
        return unregister_rc ? unregister_rc : -EBUSY;
    }
    state->active=0; state->stopping=0;
    return 0;
}
