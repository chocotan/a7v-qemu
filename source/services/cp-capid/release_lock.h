/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_CP_RELEASE_LOCK_H
#define A7M5_CP_RELEASE_LOCK_H
#define CP_RELEASE_DISABLED "disabled"
#define CP_RELEASE_PROFILE "virtual-ui-release-lock-accept-v1"
#define CP_RELEASE_QID 0x90040193u
#define CP_RELEASE_SOURCE 0x80020002u
struct cp_state;
struct cp_actor;
struct cp_ops;
/* New virtual request manager only; no Sony release-slot or physical-idle claim. */
struct cp_release_state {
    const struct cp_state *owner;
    cp_u64 lease_generation, instance_generation, logical, physical, bytes;
    unsigned enabled, initialized, requested_known, suppressed_known, deferred_known;
    volatile cp_u32 requested, suppressed, effective, deferred_outstanding;
    unsigned cookie_tag_known, hold_known, other_known;
    volatile cp_u32 cookie_tag;
    unsigned arbiter_pending, maintenance_pending, resource_completed;
    cp_u64 initial_writes, initial_readbacks;
    cp_u64 accepted, reply_enqueued, request_retired;
    /* inventory_checks is the MP-bound cross-check; inventory_unbound is the CAP-table-only
       pass the AP can force before it registers the MP models. */
    cp_u64 inventory_checks, inventory_unbound, no_frame_reads, table_bytes_checked;
    /* Explicit virtual inventory: no release-slot activation API is admitted yet. */
    unsigned notification_slots_known;
    volatile unsigned char notification_slots_active[15];
    cp_u64 notification_slot_writes, notification_slot_readbacks, notification_checks;
    /* Original403e resets requested controls0/4/1/6/7/8 before protocol ACK. */
    volatile cp_u32 reset_controls[6];
    unsigned reset_controls_known, reset_ap_priority, reset_issued, reset_tail_pending;
    cp_u32 reset_last_cookie;
    cp_u64 reset_initial_writes, reset_initial_readbacks;
    cp_u64 reset_accepted, reset_replies, reset_retired;
};
int cp_release_parameters_valid(const char *);
/* Call after cp_mp_create(), before the first native request, with fresh CP_BOUND. */
int cp_release_create(struct cp_state *, const char *);
int cp_release_routed(const struct cp_state *, cp_u32);
/* Internal shared positive inventory; preserves release business state. */
int cp_release_inventory_guard(struct cp_state *, const struct cp_actor *, const struct cp_ops *, void *);
int cp_release_dispatch(struct cp_state *, const struct cp_actor *, int, cp_u32, cp_u32,
                         void *, int, const struct cp_ops *, void *);
#endif
