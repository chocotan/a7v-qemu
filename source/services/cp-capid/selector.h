/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_CP_SELECTOR_H
#define A7M5_CP_SELECTOR_H
#define CP_SELECTOR_DISABLED "disabled"
#define CP_SELECTOR_PROFILE "virtual-ui-selector4037-v1"
#define CP_SELECTOR_QID 0x90040193u
#define CP_SELECTOR_SOURCE 0x80020002u
#define CP_SELECTOR_ORIGIN 0x55535337u
/* The adjacent original flag scanner covers exactly 26 unchecked slots. */
#define CP_SELECTOR_SLOTS 26
struct cp_state;
struct cp_actor;
struct cp_ops;
/* One local slot per original selector index; not the original Sony owner. */
struct cp_selector_slot {
    unsigned flag_known, token_known;
    volatile unsigned char flag;
    volatile cp_u32 token;
    cp_u64 revision;
};
struct cp_selector_state {
    const struct cp_state *owner;
    cp_u64 lease_generation, instance_generation, resource;
    cp_u32 origin;
    unsigned enabled, initialized;
    struct cp_selector_slot slot[CP_SELECTOR_SLOTS];
    unsigned last_index;
    cp_u64 initial_writes, initial_readbacks, readbacks, accepted;
    unsigned tail_pending, event_sent, resource_completed;
};
int cp_selector_parameters_valid(const char *);
/* After fresh release/MP create at CP_BOUND, before binding or the first request. */
int cp_selector_create(struct cp_state *, const char *);
int cp_selector_routed(const struct cp_state *, cp_u32);
int cp_selector_dispatch(struct cp_state *, const struct cp_actor *, int, cp_u32, cp_u32,
                         void *, int, const struct cp_ops *, void *);
#endif
