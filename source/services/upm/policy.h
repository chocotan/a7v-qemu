/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef M5_UPM_POLICY_H
#define M5_UPM_POLICY_H
#include "battery_contract.h"
#define BC_UI_MODEL "A7M5 isolated QEMU bring-up"
/* Scalar identity matches Kikilog v2; old task/mm cookies are never dereferenced. */
static inline int bc_actor_matches(const struct bc_actor *a, const struct bc_actor *b)
{
    return a && b && a->tgid && a->leader_cookie && a->mm_cookie &&
        a->tgid==b->tgid && a->start_time_ns==b->start_time_ns &&
        a->start_boottime_ns==b->start_boottime_ns &&
        a->leader_cookie==b->leader_cookie && a->mm_cookie==b->mm_cookie;
}
static inline int bc_model_matches(const void *model, int bytes)
{
    return model && bytes==(int)sizeof(BC_UI_MODEL) &&
        !memcmp(model,BC_UI_MODEL,sizeof(BC_UI_MODEL));
}
static inline int bc_queue_ready(bc_u32 queued, bc_u32 async_callbacks,
                                 bc_u32 broadcast, bc_u32 sync_callback)
{
    return !queued && async_callbacks==1 && broadcast<=1 && sync_callback==1;
}
#endif
