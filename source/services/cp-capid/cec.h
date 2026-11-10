/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_CP_CEC_H
#define A7M5_CP_CEC_H
#define CP_CEC_QID 0x909c015bu
#define CP_CEC_DISABLED "disabled"
#define CP_CEC_PROFILE "virtual-ui-cec-power-v1"
struct cp_state;
struct cp_actor;
struct cp_ops;
/* Local virtual control and state objects, never native CP/driver layout overlays. */
enum cp_cec_logical_state { CP_CEC_OFF, CP_CEC_ON };
struct cp_cec_control {
    const struct cp_state *owner;
    cp_u64 generation;
    volatile unsigned power;
    unsigned initialized;
};
struct cp_cec_state {
    const struct cp_state *owner;
    cp_u64 generation, instance_generation, logical, physical, bytes;
    unsigned enabled, initialized, suspended, known;
    int status;
    enum cp_cec_logical_state logical_state;
    unsigned desired_power, applied_power;
    struct cp_cec_control control;
    struct cp_cec_control *controller;
    cp_u64 initial_writes, initial_readbacks;
    cp_u64 apply_count, control_readbacks, get_count, commits, rollbacks;
};
int cp_cec_parameters_valid(const char *, int initial_power);
int cp_cec_create(struct cp_state *, const char *, int initial_power);
/* Internal GET only: no unproved public 0201/8201 packet is admitted. */
int cp_cec_get_power(struct cp_state *, unsigned *);
int cp_cec_routed(const struct cp_state *, cp_u32);
int cp_cec_dispatch(struct cp_state *, const struct cp_actor *, int, cp_u32, cp_u32,
                    void *, int, const struct cp_ops *, void *);
#endif
