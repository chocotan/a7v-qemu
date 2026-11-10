/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_DMM_AUDIO_CORE_H
#define A7M5_DMM_AUDIO_CORE_H
#include "dmm_audio_api.h"
/* These are functional leases. They are never passed off as native CP RAM slots. */
struct da_span { da_u64 physical, bytes; };
struct da_slot {
    struct da_lease lease;
    void *view;
    unsigned active, published, generation;
};
struct da_ops {
    int (*map)(void *, da_u64 physical, size_t bytes, void **view);
    int (*unmap)(void *, void *view, size_t bytes);
    int (*queue)(void *, da_u32, struct da_queue *);
    int (*allocate)(void *, da_u32, void **, unsigned);
    void (*source)(void *, void *, da_u32);
    int (*send)(void *, da_u32, void *);
    int (*release)(void *, da_u32, void *);
    int (*interrupted)(void *);
};
struct da_state {
    da_u64 base, span_bytes;
    da_u64 instance, serial, requests, replies, request_frees, reply_frees, rejected;
    struct da_actor actor;
    struct da_slot slot[DA_SLOTS];
    unsigned initialized, actor_bound, pending, stopped, mode;
    struct da_record last, first_failure;
};
int da_actor_equal(const struct da_actor *, const struct da_actor *);
int da_layout_valid(da_u64 base, da_u64 bytes, const struct da_span *forbidden, unsigned count);
int da_initialize(struct da_state *, da_u64 instance, const char *model, unsigned mode,
                  da_u64 base, da_u64 bytes, const struct da_span *forbidden, unsigned count);
int da_request_valid(da_u32 qid, da_u32 source, int synchronous, const void *, int bytes);
int da_pcm_footprint(da_u64 pcm16_bytes, da_u64 *actual, da_u64 *reported);
int da_audio_span_valid(da_u64 ap_owned_bytes, da_u64 cp_extent_bytes, da_u64 pcm16_bytes);
int da_claim(struct da_state *, const struct da_actor *, const struct da_ops *, void *, struct da_lease *);
int da_resolve(struct da_state *, const struct da_actor *, const struct da_lease *, da_u64 offset,
               size_t bytes, void **);
int da_write(struct da_state *, const struct da_actor *, const struct da_lease *, da_u64,
             const void *, size_t);
int da_read(struct da_state *, const struct da_actor *, const struct da_lease *, da_u64, void *, size_t);
/* Only unpublished leases can be released. 8021/8022 are deliberately fail-stop. */
int da_release_unpublished(struct da_state *, const struct da_actor *, const struct da_lease *,
                            const struct da_ops *, void *);
/* Allocation and metadata query share the same real backing and native ownership path. */
int da_refuse(struct da_state *, const struct da_actor *, int synchronous, da_u32 qid, da_u32 source,
              void *, int bytes, int error);
int da_native_dispatch(struct da_state *, const struct da_actor *, int synchronous, da_u32 qid, da_u32 source,
                       void *, int bytes, const struct da_ops *, void *);
int da_dispatch(struct da_state *, const struct da_actor *, int synchronous, da_u32 qid, da_u32 source,
                void *, int bytes, const struct da_ops *, void *);
#endif
