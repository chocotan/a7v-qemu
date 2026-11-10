/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef M5_KIKILOG_POLICY_H
#define M5_KIKILOG_POLICY_H
#include "core.h"
#define KL_UI_MODEL "A7M5 isolated QEMU bring-up"
/* Address cookies are integers only: never reconstruct/dereference old objects. */
struct kl_actor {
    kl_u32 tgid;
    kl_u64 start_time_ns, start_boottime_ns;
    unsigned long leader_cookie, mm_cookie;
};
static inline int kl_actor_matches(const struct kl_actor *saved,
                                   const struct kl_actor *live)
{
    return saved && live && saved->tgid && saved->leader_cookie && saved->mm_cookie &&
           saved->tgid==live->tgid && saved->start_time_ns==live->start_time_ns &&
           saved->start_boottime_ns==live->start_boottime_ns &&
           saved->leader_cookie==live->leader_cookie && saved->mm_cookie==live->mm_cookie;
}
static inline int kl_model_matches(const void *data,int bytes)
{
    return data && bytes==(int)sizeof(KL_UI_MODEL) &&
           !memcmp(data,KL_UI_MODEL,sizeof(KL_UI_MODEL));
}
#endif
