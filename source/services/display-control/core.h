/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_DISPLAY_CONTROL_CORE_H
#define A7M5_DISPLAY_CONTROL_CORE_H
#ifdef __KERNEL__
#include <linux/types.h>
#include <linux/string.h>
typedef u32 dc_u32;
typedef u64 dc_u64;
#else
#include <stdint.h>
#include <stddef.h>
#include <string.h>
typedef uint32_t dc_u32;
typedef uint64_t dc_u64;
#endif
#define DC_PROFILE "display-control-ui-v1"
#define DC_INFO_PROFILE "virtual-vdf-info-v1"
#define DC_DT_MODEL "A7M5 isolated QEMU bring-up"
#define DC_QID 0x92840747u
#define DC_BAD (-1024)
#define DC_BUSY (-1018)
#define DC_UNCERTAIN (-1020)
#define DC_NOT_CALLED 1
#include "fields.h"
#define DC_FAILED_FIRST 32u
#define DC_FAILED_COUNT 28u
#define DC_SLOTS (DC_FAILED_FIRST+DC_FAILED_COUNT)
struct dc_failed_contract { unsigned command, request_bytes; };
extern const struct dc_failed_contract dc_failed_contracts[DC_FAILED_COUNT];
#define DC_MAX_REQUEST 776u
#define DC_RECORD_BYTES 40u
#define DC_LAYOUT_RECORDS 24u
#define DC_LAYOUT_STRIDE 32u
#define DC_LAYOUT_BYTES (DC_LAYOUT_RECORDS * DC_LAYOUT_STRIDE)

enum dc_slot { DC_PANEL, DC_REVERSE, DC_LCD, DC_LUT, DC_BOOT_SETTING,
               DC_OSD_13F, DC_OSD_155, DC_NOTIFY_142, DC_FONT, DC_OSD_15B,
               DC_TC_STEPPING_0422, DC_TC_0302, DC_TC_0421, DC_TC_041F,
               DC_DEVICE_INFO_0165, DC_OSD_ONOFF_0154,
               DC_PANEL_BRIGHTNESS_SLOPE_013A=16, DC_YUV_LAYOUT_0148=17,
               DC_ASYNC_GATE_0500=18, DC_LAYOUT_OPTIONS_0144=19, DC_OSD_0162=20,
               DC_OSD_014C=21, DC_FINDER_HDR_0172=22, DC_CONTROL_0143=23,
               DC_CONTROL_041D=24, DC_MODE_0145=25, DC_ADF_PATH_0301=26, DC_CONTROL_0170=27, DC_CONTROL_0110=28, DC_COLOR_014E=29, DC_CONTROL_015D=30, DC_YUV_READ_013E=31 };
enum dc_owner { DC_NONE, DC_CALLER, DC_PROVIDER, DC_RECEIVER, DC_FREED, DC_UNRESOLVED };
struct dc_actor {
    dc_u32 tgid, is_im;
    dc_u64 start_time, start_boottime, exec_id, leader_cookie, mm_cookie;
};
struct dc_device_info {
    unsigned panel_width, panel_height, panel_aspect, evf_width, evf_height, evf_aspect;
};
/* Full u32 for panel/TC/OSD/slope/gate/virtual modes;013e is the known failed resultffffffff.
 * 0144 summary is bounded to32B; its actual live resource is layout_options.bank[active]. */
struct dc_value { unsigned known, bytes; dc_u64 revision; unsigned char payload[32]; dc_u32 scalar; };
struct dc_async_gate {
    unsigned known;
    dc_u32 gate, saved_source;
    dc_u64 generation, revision;
};
/* Owned functional layout cache; dirty stays pending, with no physical apply callback.
 * Metadata is meaningful only when known==1; bank[active] is the live768B resource.
 * Publish/rollback is transactional, not the original CP chooser/send/store ordering. */
struct dc_layout_options {
    unsigned char bank[2][DC_LAYOUT_BYTES];
    unsigned active, known, bytes, records, dirty_pending;
    unsigned last_input_bytes, converted_bytes;
    dc_u64 generation, revision;
};
struct dc_queue { dc_u32 queued, async_callbacks, broadcast, sync_callback; };
struct dc_record {
    dc_u64 sequence, generation, request, reply;
    dc_u32 qid, source, command;
    int bytes, transport_sync, error, allocate_rc, send_rc, request_free_rc, reply_free_rc;
    unsigned raw_bytes, reply_bytes, committed, published, rollback;
    unsigned value_slot;
    dc_u32 value_scalar;
    int value_readback_rc;
    enum dc_owner request_owner, reply_owner;
    unsigned char raw[DC_RECORD_BYTES];
};
struct dc_state {
    dc_u64 generation, requests, commits, replies, request_frees, reply_frees, rejected, outside;
    unsigned initialized, owner_bound, pending, uncertain;
    dc_u32 main_source;
    struct dc_actor owner;
    struct dc_value values[DC_SLOTS];
    struct dc_fields fields;
    unsigned failed_request_bytes;
    unsigned char failed_request[176];
    struct dc_async_gate async_gate;
    struct dc_layout_options layout_options;
    struct dc_record last, first_failure;
};
/* Native public delivery is inline. No second raster, OSAL receiver, or completion worker. */
struct dc_ops {
    int (*queue)(void *, dc_u32, struct dc_queue *);
    int (*allocate)(void *, dc_u32, void **, unsigned);
    void (*source)(void *, void *, dc_u32);
    int (*send)(void *, dc_u32, void *);
    int (*release)(void *, dc_u32, void *);
    int (*interrupted)(void *);
};
int dc_parameters_valid(int ui_only, const char *profile);
int dc_initialize(struct dc_state *, dc_u64 generation);
/* Explicit functional source, before requests/owner binding; immutable within this generation.
 * Wire aspect: 0=NONE, 1=4:3, 2=16:9, 3=3:2. Configuration submits no transport or frame. */
int dc_device_info_configure(struct dc_state *, dc_u64 generation, const struct dc_device_info *);
int dc_actor_equal(const struct dc_actor *, const struct dc_actor *);
int dc_endpoint_supported(dc_u32 qid);
int dc_source_valid(dc_u32 source);
int dc_readback(const struct dc_state *, unsigned slot, struct dc_value *);
/* Caller serializes; pending rejects callback reentry. All requests still use osal_snd_msg,
 * including commands which wait for a separate native 12B completion or 18B data reply. transport_sync=1
 * is the borrowed-buffer OSAL sync ABI, and is deliberately unsupported. */
int dc_dispatch(struct dc_state *, const struct dc_actor *, int transport_sync,
                dc_u32 qid, dc_u32 source, void *body, int bytes, const struct dc_ops *, void *);
#endif
