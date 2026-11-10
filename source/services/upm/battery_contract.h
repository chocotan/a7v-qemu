/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef M5_UPM_BATTERY_CONTRACT_H
#define M5_UPM_BATTERY_CONTRACT_H
#ifdef __KERNEL__
#include <linux/types.h>
#include <linux/errno.h>
#include <linux/string.h>
typedef u32 bc_u32;
typedef u64 bc_u64;
#else
#include <stdint.h>
#include <stddef.h>
#include <errno.h>
#include <string.h>
typedef uint32_t bc_u32;
typedef uint64_t bc_u64;
#endif
#define BC_QID 0x80924222u
#define BC_UPDATE_QID 0x80924224u
#define BC_SOURCE 0x80920021u
#define BC_BKID 0x00920013u
#define BC_BYTES 16u
#define BC_BAD (-1024)
#define BC_UNAVAILABLE (-1018)
#define BC_NO_CONSUMER (-1020)
struct bc_actor {
    bc_u32 tgid;
    bc_u64 start_time_ns, start_boottime_ns;
    unsigned long leader_cookie, mm_cookie;
};
struct bc_subscription { bc_u32 bkid, selector, upper, lower, status; int live; };
struct bc_notify { int present; bc_u32 qid, source, words[4]; bc_u64 token; };
struct bc_state {
    unsigned level, lower, upper;
    int initialized, pending, in_flight, native_retained, last_error;
    struct bc_subscription sub;
    struct bc_actor owner;
    struct bc_notify notice;
    bc_u64 generation, attempts, delivered, requests, gets, rejected;
    bc_u32 last_command, last_source;
};
int bc_init(struct bc_state *, unsigned level, unsigned lower, unsigned upper);
int bc_evaluate(const struct bc_state *, const struct bc_subscription *, bc_u32 *);
int bc_add(struct bc_state *, const struct bc_actor *, bc_u32 selector, bc_u32 bkid);
int bc_get(const struct bc_state *, const struct bc_actor *, bc_u32 selector, bc_u32 bkid, bc_u32 *);
int bc_del(struct bc_state *, const struct bc_actor *, bc_u32 bkid);
int bc_dispatch(struct bc_state *, const struct bc_actor *, bc_u32 qid, bc_u32 source,
                void *body, size_t bytes, struct bc_notify *);
/* Host model control only: no wire-114 interpretation and no automatic send. */
int bc_change_level(struct bc_state *, const struct bc_actor *, unsigned level);
int bc_notify_finish(struct bc_state *, const struct bc_actor *, bc_u64 token,
                     int result, int native_retained);
#endif
