/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_CP_COLD_NORMAL_H
#define A7M5_CP_COLD_NORMAL_H
#define CP_COLD_DISABLED "disabled"
#define CP_COLD_PROFILE "virtual-cold-stage0-normal-v1"
#define CP_COLD_SOURCE 0x90bf0274u
#define CP_COLD_DESTINATION 0x80020002u
#define CP_COLD_RESET_DESTINATION 0x90040193u
struct cp_state;
struct cp_actor;
struct cp_ops;
/* A one-entry virtual work queue, not an original CP RTOS queue or release completion. */
struct cp_cold_normal {
    unsigned enabled, stage, eligible, attempted, pending, quarantined;
    unsigned reset_queued, reset_completed, notification_enqueued;
    unsigned reset_owner, notification_owner;
    cp_u32 boot_words[9];
    cp_u64 generation, instance, actor, reset_pointer, notification_pointer;
    cp_u64 transitions, notifications;
    unsigned char reset_wire[12], notification_wire[12];
    int error, reset_alloc_rc, notification_alloc_rc, send_rc, cleanup_rc;
};
int cp_cold_parameters_valid(const char *,const cp_u32 *,unsigned);
int cp_cold_create(struct cp_state *,const char *,const cp_u32 *,unsigned);
/* Explicit virtual initialization event: first actual CAP enable, with the same im owner.
 * Original stage0 normal/raw0 is source-proven; physical stage timing is not claimed. */
int cp_cold_after_cap_enable(struct cp_state *,const struct cp_actor *,const struct cp_ops *,void *);
#endif
