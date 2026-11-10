/* SPDX-License-Identifier: GPL-2.0-only */
#include "control.h"
#define MPC_INITIALIZED 0x4d504333u

static int owner_valid(const struct mpc_owner *o)
{
    return o && o->instance && o->generation && o->actor;
}

static int owned(const struct mpc_control *c, const struct mpc_owner *o)
{
    return c && owner_valid(o) && c->initialized == MPC_INITIALIZED &&
           c->owner.instance == o->instance &&
           c->owner.generation == o->generation && c->owner.actor == o->actor;
}

int mpc_initialize(struct mpc_control *c, const struct mpc_owner *owner,
                   const char *profile, mpc_u32 boot_mode)
{
    struct mpc_owner copy;
    if (!c || c->initialized || !owner_valid(owner) || !profile ||
        strcmp(profile, MPC_PROFILE) || boot_mode > 255u) return MPC_BAD;
    copy = *owner;
    memset(c, 0, sizeof(*c));
    c->owner = copy;
    c->revision = 1;
    c->current_state = MPC_INIT; /* CP b90e120..e140 installs and enters slot1. */
    c->requested = MPC_NONE;
    c->boot_mode = boot_mode;
    c->initialized = MPC_INITIALIZED;
    return 0;
}

int mpc_readback(const struct mpc_control *c, const struct mpc_owner *owner,
                 struct mpc_control *out)
{
    if (!owned(c, owner) || !out) return MPC_BAD;
    memcpy(out, c, sizeof(*out));
    return 0;
}

int mpc_consume_op3(struct mpc_control *c, const struct mpc_owner *owner,
                    mpc_u32 qid, mpc_u32 source, int sync,
                    const void *body, size_t bytes)
{
    static const unsigned char op3[4] = {3, 0, 0, 0};
    struct mpc_control next;
    mpc_u32 target, cancel = 0;
    unsigned i;
    if (!owned(c, owner) || qid != MPC_QID || source != MPC_SOURCE || sync ||
        !body || bytes != sizeof(op3) || memcmp(body, op3, sizeof(op3)) ||
        c->requested != MPC_NONE || c->boot_mode > 255u ||
        c->current_state < MPC_INIT || c->current_state > MPC_WAIT_FINAL_SCREEN ||
        c->reserved || (c->pending_actions & ~7u) ||
        c->revision == ~(mpc_u64)0 || c->consumed == ~(mpc_u64)0) return MPC_BAD;
    target = c->current_state;
    if ((target == MPC_INIT || target == MPC_EARLY_DRAWING) && !(c->boot_mode & 1)) {
        if (target == MPC_EARLY_DRAWING) cancel |= 1u << 2; /* old exit b90e2d6 */
        cancel |= 1u << 1; /* target entry b90e9d0 -> b90d77c */
        target = MPC_WAIT_FINAL_SCREEN;
    }
    /* shortcut: only op3 plus an empty post-dispatch action sweep; port the
     * actual action0/1/2 executors before accepting any uncancelled work. */
    if (c->pending_actions & ~cancel) return MPC_BAD;
    next = *c;
    if (target != next.current_state) {
        next.requested = target; /* b90e1b0; consumed by b90dcc0 */
        next.pending_actions &= ~cancel;
        next.current_state = next.requested; /* b90dcfe old exit -> bind -> new entry */
        next.requested = MPC_NONE;
    }
    /* b90d78c, reached with no work: clear mask and first word, keep argument. */
    next.pending_actions = 0;
    for (i = 0; i < 3; ++i) next.actions[i].actor = 0;
    ++next.revision;
    ++next.consumed;
    *c = next;
    return 0;
}
