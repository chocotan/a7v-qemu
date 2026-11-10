/* SPDX-License-Identifier: GPL-2.0-only */
#include "core.h"
int cp_display_profile_valid(const char *profile)
{ return profile && (!strcmp(profile,CP_DISPLAY_DISABLED) || !strcmp(profile,CP_DISPLAY_PROFILE)); }
int cp_display_bind(struct cp_state *s,const char *profile)
{
    if (!s || s->phase==CP_UNBOUND || s->display_enabled || !cp_display_profile_valid(profile)) return CP_BAD;
    s->display_enabled=!strcmp(profile,CP_DISPLAY_PROFILE); return 0;
}
int cp_display_routed(const struct cp_state *s,cp_u32 qid)
{ return s && s->display_enabled && qid==CP_DISPLAY_QID; }
int cp_display_route(const struct cp_state *s,int sync,cp_u32 qid,void *body,const struct cp_ops *o,void *c)
{
    if (!cp_display_routed(s,qid) || !o || !o->display_send || !o->display_sync_send) return CP_BAD;
    /* No CP lock/transaction is held here. Display validates its own native metadata/actor
     * and owns its trylock/reentry/rollback. A high8 reply never re-enters public. */
    return sync ? o->display_sync_send(c,qid,body) : o->display_send(c,qid,body);
}
