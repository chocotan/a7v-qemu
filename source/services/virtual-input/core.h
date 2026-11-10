/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_VIRTUAL_INPUT_CORE_H
#define A7M5_VIRTUAL_INPUT_CORE_H
#ifdef __KERNEL__
#include <linux/types.h>
#include <linux/stddef.h>
typedef u32 vp_u32;
typedef s32 vp_i32;
typedef u64 vp_u64;
#else
#include <stddef.h>
#include <stdint.h>
typedef uint32_t vp_u32;
typedef int32_t vp_i32;
typedef uint64_t vp_u64;
#endif
#include "keys.h"
#define VP_RECV_QID 0x807a0020u
/* Original allocator default source, never the producer's owned identity. */
#define VP_GETTER_SOURCE 0xa5a5a5a5u
#define VP_STATUS_UNKNOWN 0x7fffffffu
#define VP_MAIN_RECV_READY 1u
struct vp_actor {
    vp_u32 tgid;
    vp_u64 start_ns, boot_ns, exec_id;
    unsigned long leader, mm;
};
struct vp_edge { vp_u32 key_code, sub_key_code; vp_i32 status; vp_u32 ex_info; };
struct vp_phy { vp_u32 key_code, sub_key_code; vp_i32 status; vp_u32 ex_info, from_type; };
struct vp_status { vp_u32 opcode; struct vp_phy phy; };
struct vp_snapshot {
    vp_u64 lease, generation, event_serial, attempts;
    vp_u32 qid, count, opened, active, pending, uncertain, retained, reader_bound;
    struct vp_phy keys[VP_KEY_COUNT];
    vp_u64 status_ok, status_unknown, status_rejected;
    vp_i32 last_status_error;
    vp_u32 last_status_source, last_status_bytes, last_status_tgid;
};
struct vp_state {
    unsigned long self, registration;
    struct vp_actor writer, reader;
    vp_u64 lease, generation, event_serial, attempt_serial, token;
    vp_u32 qid, opened, active, pending, uncertain;
    struct vp_phy keys[VP_KEY_COUNT];
    struct vp_edge candidate;
    void *retained;
    vp_u64 status_ok, status_unknown, status_rejected;
    vp_i32 last_status_error;
    vp_u32 last_status_source, last_status_bytes, last_status_tgid;
};
enum vp_outcome { VP_NOT_ENQUEUED, VP_ENQUEUED, VP_SEND_UNCERTAIN };
struct vp_result { enum vp_outcome outcome; int send_rc, free_rc; void *retained; };
struct vp_transport {
    /* A real consumer or the explicitly bounded resident-AP lease is required. */
    int (*receiver_live)(void *);
    int (*allocate)(void *,vp_u32,void **,unsigned);
    void (*set_source)(void *,void *,vp_u32);
    enum vp_outcome (*send)(void *,vp_u32,void *,int *);
    int (*release)(void *,vp_u32,void *);
};
/* Serialize core calls externally; pending makes unlocked async delivery safe. */
int vp_qid_valid(vp_u32);
int vp_receiver_shape_valid(vp_u32 queued,vp_u32 waiters,vp_u32 broadcast,vp_u32 sync);
int vp_actor_equal(const struct vp_actor *,const struct vp_actor *);
int vp_init(struct vp_state *,vp_u32);
int vp_attach(struct vp_state *,unsigned long);
int vp_bind_reader(struct vp_state *,const struct vp_actor *);
int vp_open(struct vp_state *,const struct vp_actor *);
int vp_close(struct vp_state *,const struct vp_actor *);
int vp_activate(struct vp_state *,const struct vp_actor *,vp_u64,vp_u32);
int vp_prepare(struct vp_state *,const struct vp_actor *,vp_u64,const struct vp_edge *,vp_u64 *);
int vp_query(struct vp_state *,const struct vp_actor *,vp_u32,vp_u32,void *,size_t);
/* Complete trusted 24B requests receive the original UNKNOWN status on error. */
int vp_sync_reply(struct vp_state *,const struct vp_actor *,vp_u32,vp_u32,void *,size_t);
int vp_readback(const struct vp_state *,const struct vp_actor *,struct vp_snapshot *);
struct vp_result vp_deliver(const struct vp_state *,const struct vp_actor *,vp_u64,vp_u64,
                           const struct vp_transport *,void *);
int vp_finish(struct vp_state *,const struct vp_actor *,vp_u64,vp_u64,struct vp_result);
#endif
