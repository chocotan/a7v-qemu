/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef M5_BOOT_FACTOR_CORE_H
#define M5_BOOT_FACTOR_CORE_H
#ifdef __KERNEL__
#include <linux/types.h>
#include <linux/string.h>
#include <linux/errno.h>
typedef u32 bf_u32;
typedef u64 bf_u64;
#else
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <errno.h>
typedef uint32_t bf_u32;
typedef uint64_t bf_u64;
#endif
#define BF_QID 0x80924127U
#define BF_SOURCE 0xa5a5a5a5U
#define BF_GET 0x00920111U
#define BF_BYTES 40U
#define BF_WORDS 9U
#define BF_MODEL_TAG "boot-factor-ui-memory-v1"
#define BF_UI_MODEL "A7M5 isolated QEMU bring-up"
struct bf_actor {
    bf_u32 tgid;
    bf_u64 start_time_ns, start_boottime_ns;
    unsigned long leader_cookie, mm_cookie;
};
struct bf_state {
    /* The only record copy belongs to this instance and never changes after init. */
    unsigned char record[BF_BYTES];
    struct bf_actor owner, last_actor;
    bf_u64 instance, requests, gets, rejected, transport_unable_to_reject;
    bf_u32 last_source, last_qid, last_command;
    unsigned char last_raw[BF_BYTES];
    size_t last_size, last_raw_bytes;
    int last_rc, active, stopping, quarantined, bound;
};
int bf_model_matches(const void *data, int bytes);
int bf_actor_matches(const struct bf_actor *saved, const struct bf_actor *live);
/* This is domain validation, never proof of Sony physical field meanings. */
bf_u32 bf_project_domains(const unsigned char *wire, size_t size, bf_u32 out[BF_WORDS]);
/* Zero-initialize state before init; a live/quarantined record cannot be replaced. */
int bf_init(struct bf_state *state, const bf_u32 *words, size_t count,
            int ui_memory_only, const char *model_tag, bf_u64 instance);
/* All functions are serialized by the adapter. Rejections never modify body. */
int bf_query(struct bf_state *state, bf_u64 instance, const struct bf_actor *actor,
             bf_u32 qid, bf_u32 source, void *body, size_t size);
int bf_queue_available(bf_u32 queued, bf_u32 async_callbacks,
                       bf_u32 broadcast, bf_u32 sync_callback);
int bf_stop_begin(struct bf_state *state, unsigned live_callbacks);
int bf_stop_finish(struct bf_state *state, int unregister_rc, unsigned live_callbacks);
#endif
