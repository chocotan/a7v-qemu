/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_CP_HDMI_H
#define A7M5_CP_HDMI_H
#define CP_HDMI_PROFILE "disconnected-control-v1"
#define CP_CAPID_ONLY "capid-only"
#define CP_HDMI_QID 0x909a015au
#define CP_ADF_QID 0x9058003fu
#define CP_LEVEL_QID 0x912f0335u
#define CP_ONEWAY_QID 0x91170319u
struct cp_state;
/* Local functional structures, never overlays for unknown native CP layouts. */
struct cp_object {
    const struct cp_state *owner;
    cp_u64 generation, bytes;
};
enum cp_connector { CP_CONNECTOR_UNKNOWN, CP_CONNECTOR_DISCONNECTED, CP_CONNECTOR_CONNECTED };
enum cp_route_source { CP_ROUTES_UNKNOWN, CP_ROUTES_EXPLICIT_EMPTY_EXTERNAL_V1 };
struct cp_hdmi_parameter {
    struct cp_object id;
    volatile cp_u32 premium_selector, tc_output;
    unsigned tc_known;
};
struct cp_hdmi_wrapper { struct cp_object id; struct cp_hdmi_parameter *parameter; };
struct cp_hdmi_shared { struct cp_object id; struct cp_hdmi_wrapper *wrapper; volatile unsigned char raw_premium; };
struct cp_hdmi_current { struct cp_object id; enum cp_connector state; };
struct cp_hdmi_manager {
    struct cp_object id;
    struct cp_hdmi_current *current_state;
    struct cp_hdmi_shared *shared;
};
struct cp_adf_format { struct cp_object id; volatile cp_u32 format; };
struct cp_route_inventory {
    struct cp_object id;
    enum cp_route_source source;
    enum cp_connector connector;
    cp_u32 known, count, capacity;
    const void *entries;
    cp_u32 guard244, guard246, mask, aggregate, notifications;
    unsigned char cached[3];
};
struct cp_hdmi_values { cp_u32 raw, selector, format, active, tc_output, tc_known; };
#define CP_HDMI_GENERIC_MAX 64
#define CP_ADF_PATH_KEY 0x20040202u
#define CP_LEVEL_KEY 0x912f0335u
struct cp_hdmi_model {
    unsigned enabled, created, bound;
    struct cp_hdmi_manager manager;
    struct cp_hdmi_current current_state;
    struct cp_hdmi_shared shared;
    struct cp_hdmi_wrapper wrapper;
    struct cp_hdmi_parameter parameter;
    struct cp_adf_format adf;
    struct cp_route_inventory routes;
    cp_u64 premium_writes, premium_readbacks, format_writes, format_readbacks, commits, rollbacks;
    cp_u64 tc_output_writes, tc_output_readbacks;
    /* Local functional u32 store: HDMI parameters, ADF path, digital-level enable.
     * Configuration readback only; no image processing or sensor samples. */
    unsigned generic_count;
    cp_u64 generic_writes;
    struct cp_hdmi_generic_entry { cp_u32 command, value; } generic[CP_HDMI_GENERIC_MAX];
};
int cp_hdmi_profile_valid(const char *);
int cp_hdmi_create(struct cp_state *, const char *);
int cp_hdmi_readback(const struct cp_state *, struct cp_hdmi_values *);
int cp_hdmi_set_premium(struct cp_state *, unsigned char);
int cp_hdmi_set_format(struct cp_state *, cp_u32);
int cp_hdmi_set_tc_output(struct cp_state *, cp_u32);
int cp_hdmi_set_generic(struct cp_state *, cp_u32, cp_u32);
int cp_hdmi_get_generic(const struct cp_state *, cp_u32, cp_u32 *);
int cp_hdmi_restore(struct cp_state *, const struct cp_hdmi_values *);
#endif
