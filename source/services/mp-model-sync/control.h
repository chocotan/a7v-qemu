/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef MP_CONTROL_OP3_H
#define MP_CONTROL_OP3_H
#ifdef __KERNEL__
#include <linux/types.h>
#include <linux/string.h>
typedef u32 mpc_u32;
typedef u64 mpc_u64;
#else
#include <stddef.h>
#include <stdint.h>
#include <string.h>
typedef uint32_t mpc_u32;
typedef uint64_t mpc_u64;
#endif

#define MPC_PROFILE "mp-control-op3-functional-v1"
#define MPC_QID 0x929009cdu
#define MPC_SOURCE 0x929009cfu
#define MPC_BAD (-1024)
#define MPC_NONE (~(mpc_u32)0)

enum mpc_state { MPC_INIT = 1, MPC_NORMAL = 2, MPC_EARLY_DRAWING = 3,
                 MPC_WAIT_FINAL_SCREEN = 4 };
struct mpc_owner { mpc_u64 instance, generation, actor; };
struct mpc_action { mpc_u32 actor, argument; };
/* Business memory owned by the caller under its existing instance lock. */
struct mpc_control {
    struct mpc_owner owner;
    mpc_u64 revision, consumed;
    mpc_u32 initialized, current_state, requested, boot_mode;
    mpc_u32 pending_actions, reserved;
    struct mpc_action actions[3];
};
/* Explicit functional initial condition: state1, known boot byte, empty actions.
 * This does not execute the physical CpStateInit framebuffer/Backup entry chain. */
int mpc_initialize(struct mpc_control *, const struct mpc_owner *,
                   const char *profile, mpc_u32 boot_mode);
int mpc_readback(const struct mpc_control *, const struct mpc_owner *,
                 struct mpc_control *);
/* Exact private op3 envelope; no allocation, queue registration, reply, or free.
 * Accepted => caller/receiver must release its request once after readback.
 * Rejected => entire object unchanged, request stays with caller.
 * API requires non-overlapping control and readback destination objects. */
int mpc_consume_op3(struct mpc_control *, const struct mpc_owner *, mpc_u32 qid,
                    mpc_u32 source, int sync, const void *body, size_t bytes);
#endif
