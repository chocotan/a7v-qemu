/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_CP_IMAGING_H
#define A7M5_CP_IMAGING_H
#define CP_IMAGING_QID 0x90030001u
#define CP_IMAGING_SOURCE 0x80020002u
#define CP_IMAGING_DISABLED "disabled"
#define CP_IMAGING_PROFILE "virtual-ui-imaging-config-v1"
struct cp_state;
struct cp_actor;
struct cp_ops;
struct cp_record;
/* Owned functional words, never overlays for the original CP parameter root. */
struct cp_imaging_word {
    unsigned known;
    volatile cp_u32 raw;
    cp_u64 revision;
};
struct cp_imaging_401c {
    struct cp_imaging_word accumulator;
    struct cp_imaging_word fields[6];
    unsigned char raw[16];
    unsigned known, post_handler_event_pending;
    cp_u64 revision;
};
#define CP_IMAGING_TRACKING_ORIGIN 0x55494643u
#define CP_IMAGING_DIRECT_ZOOM_ORIGIN 0x55445a4du
#define CP_IMAGING_CALLBACK_ORIGIN 0x55434243u
#define CP_IMAGING_PARAMETER_MODE_ORIGIN 0x55504d4du
#define CP_IMAGING_4022_ORIGIN 0x55414632u
#define CP_IMAGING_4022_FIELDS_KNOWN 0x7fffu
typedef char cp_imaging_u16_size[(sizeof(unsigned short) == 2) ? 1 : -1];
/* Independent virtual resource, never an overlay or Sony P/G/2fa/927 initial state. */
struct cp_imaging_4022 {
    const struct cp_state *owner;
    cp_u64 generation, instance_generation, resource;
    cp_u64 revision, initial_writes, initial_readbacks;
    unsigned origin, fields_known, gate_known, clear_state_known, change_counter_known;
    unsigned state_804_known, value_89c_known;
    volatile cp_u32 af_area;
    volatile unsigned short spot_x, spot_y;
    volatile unsigned short focus_area_local_num, focus_area_semiwide_num;
    volatile unsigned short focus_area_semimulti_num, focus_area_semiwide_num_ex;
    volatile cp_u32 spot_size, tracking_mode, horizontal_and_vertical_state, registered_state;
    volatile cp_u32 custom_mr_execution_state, custom_mr_recall_checkbox_status;
    volatile unsigned short frame_width, frame_height;
    /* 4023 shares the same original P object: P+0x804 u32 and P+0x89c u8. */
    volatile cp_u32 state_804;
    volatile unsigned char value_89c;
    volatile unsigned char gate, clear_state, change_counter;
    unsigned post_handler_event_pending, route_record_sent, checker_executed;
    unsigned resource_completed, downstream_applied;
};
/* Explicit virtual UI mode and a private job slot, not an original CP RTOS queue. */
struct cp_imaging_tracking {
    const struct cp_state *owner;
    cp_u64 generation, instance_generation, resource;
    cp_u64 initial_writes, initial_readbacks, submitted;
    unsigned origin, mode_known;
    volatile cp_u32 mode;
    unsigned queued, work_bytes, dequeued, processed, completed, post_handler_event_pending;
    unsigned char work[12];
};
struct cp_imaging_bulk {
    unsigned copied;
    cp_u64 revision;
    unsigned char data[208];
};
struct cp_imaging_state {
    unsigned enabled;
    const struct cp_state *owner;
    cp_u64 generation, instance_generation;
    struct cp_imaging_word word40b8, word402a, word40af, word4043;
    /* 40ed writes bool; conditional original external helper remains pending. */
    struct cp_imaging_word face_detection_override;

    struct {
        volatile unsigned char enabled, mode;
        unsigned enabled_known, mode_known;
        cp_u64 revision;
    } policy416f;
    struct cp_imaging_word direct_zoom;
    unsigned direct_zoom_origin;
    cp_u64 direct_zoom_initial_writes, direct_zoom_initial_readbacks;
    struct cp_imaging_word parameter_mode;
    unsigned parameter_mode_origin;
    cp_u64 parameter_mode_initial_writes, parameter_mode_initial_readbacks;
    struct cp_imaging_401c block401c;
    struct cp_imaging_4022 block4022;
    struct cp_imaging_tracking tracking;
    struct cp_imaging_callback {
        unsigned origin, queued, work_bytes, dequeued, processed, completed, post_handler_event_pending;
        cp_u64 submitted;
        unsigned char work[28];
    } callback;
    volatile unsigned char common_dirty;
    unsigned dirty_pending; /* Dirty downstream work remains pending; no apply/clear path. */
    unsigned post_handler_event_pending; /* Local boundary only; no original RTOS event execution. */
    cp_u64 dirty_revision, accepted, handler_effects, readbacks;
    cp_u64 unavailable_prepares, unavailable_controls;
    cp_u32 last_unavailable_cookie;
};
/* Fresh cp_initialize() state only; disabled is the default, not a Sony initial value. */
int cp_imaging_bind(struct cp_state *, const char *);
int cp_imaging_routed(const struct cp_state *, cp_u32);
int cp_imaging_dispatch(struct cp_state *, const struct cp_actor *, int, cp_u32, cp_u32,
                        void *, int, const struct cp_ops *, void *);
#endif
