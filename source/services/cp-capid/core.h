/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_CP_CAPID_CORE_H
#define A7M5_CP_CAPID_CORE_H
#ifdef __KERNEL__
#include <linux/types.h>
#include <linux/string.h>
typedef u64 cp_u64;
typedef u32 cp_u32;
#else
#include <stddef.h>
#include <stdint.h>
#include <string.h>
typedef uint64_t cp_u64;
typedef uint32_t cp_u32;
#endif
#include "hdmi.h"
#include "dmm_audio.h"
#include "display_route.h"
#include "mp.h"
#include "imaging.h"
#include "imaging_params.h"
#include "cec.h"
#include "release_lock.h"
#include "selector.h"
#include "cold_normal.h"
#define CP_MODEL "cp-capid-native-empty-ring-v1"
#define CP_DT_MODEL "A7M5 isolated QEMU bring-up"
#define CP_TABLE_BYTES 0x4014u
#define CP_SPAN 0x20000000ULL
#define CP_LOGICAL 0x640000000ULL
#define CP_PHYSICAL 0x250000000ULL
#define CP_QID 0x9004015eu
#define CP_SYNC_QID 0x92850750u
#define CP_SYNC_SOURCE 0x8285074fu
#define CP_BAD (-1024)
#define CP_BUSY (-1018)
#define CP_QUARANTINED (-1020)
#define CP_NOT_CALLED 1

static inline unsigned cp_record_prefix_bytes(cp_u32 qid, int size, const void *body)
{
    unsigned limit = qid == CP_RELEASE_QID ? 16u : qid == MPS_QID ? 8u : (qid == CP_HDMI_QID || qid == CP_CEC_QID) ? 12u : qid == CP_ADF_QID ? 36u :
                     qid == CP_DISPLAY_QID ? 40u : qid == CP_QID ? 24u : qid == 0x9061003cu && size == 40 ? 40u : 36u;
    if (size <= 0 || !body) return 0;
    if (qid == CP_IMAGING_QID) {
        const unsigned char *raw = body;
        unsigned command = size >= 4 ? (unsigned)raw[2] | ((unsigned)raw[3] << 8) : 0;
        limit = 8;
        if (command == 0x401c && size == 24) limit = 24;
        else if (command == 0x4028 && size == 32) limit = 32;
        else if ((command == 0x40b8 || command == 0x402a || command == 0x40af || command == 0x4070) && size == 12) limit = 12;
    }
    return (unsigned)size < limit ? (unsigned)size : limit;
}

enum cp_phase { CP_UNBOUND, CP_BOUND, CP_ADDRESS_SENT, CP_STOPPED, CP_HEADER_SYNCED, CP_ENABLED };
enum cp_owner { CP_OWNER_NONE, CP_OWNER_CALLER, CP_OWNER_PROVIDER, CP_OWNER_AP_QUEUE, CP_OWNER_FREED, CP_OWNER_UNCERTAIN };
struct cp_actor {
    cp_u32 tgid, is_im;
    cp_u64 start_time, start_boottime, self_exec_id, leader_cookie, mm_cookie;
};
struct cp_resource { cp_u64 generation, logical, physical, bytes; };
struct cp_queue { cp_u32 queued, async_callbacks, broadcast, sync_callback; };
/* All operations perform real work; the native and host adapters use this same delivery path. */
struct cp_ops {
    int (*read)(void *, cp_u64, void *, size_t);
    int (*write)(void *, cp_u64, const void *, size_t);
    int (*publish)(void *);
    int (*queue)(void *, cp_u32, struct cp_queue *);
    int (*allocate)(void *, cp_u32, void **, unsigned);
    void (*source)(void *, void *, cp_u32);
    int (*send)(void *, cp_u32, void *);
    int (*release)(void *, cp_u32, void *);
    int (*interrupted)(void *);
    int (*dmm_identity)(void *,struct da_identity *);
    int (*dmm_transport)(void *,const struct da_actor *,int,da_u32,da_u32,void *,int,
                         struct da_record *,const struct da_guard *);
    int (*display_send)(void *,cp_u32,void *);
    int (*display_sync_send)(void *,cp_u32,void *);
    int (*message_info)(void *,void *,cp_u32 *,int *);
    int (*mp_interrupted)(void *);
};
struct cp_record {
    cp_u64 sequence;
    struct cp_actor actor;
    cp_u64 request_pointer, reply_pointer;
    cp_u32 qid, source, command;
    int size, synchronous, error, queue_rc, allocate_rc, send_rc;
    int request_free_rc, reply_free_rc, rollback_rc, publish_rc;
    /* How far cp_release_dispatch got before it refused; diagnostic only. */
    int release_stage;
    unsigned raw_bytes, reply_bytes, published, table_uncertain, control_uncertain;
    int setter_rc, readback_rc;
    int cec_metadata_rc, cec_interrupt_rc;
    int release_metadata_rc, release_interrupt_rc, release_inventory_rc, release_queue_native_rc;
    cp_u32 release_cookie, release_requested, release_suppressed, release_effective;
    struct cp_hdmi_values control_before, control_after;
    enum cp_owner request_owner, reply_owner;
    unsigned char raw[40];
    struct cp_queue queue;
};
/* Local slot values; no original CP initial-state claim. Last-command fields diagnose writes. */
struct cp_imaging_params {
    cp_u32 value[CP_IMAGING_PARAM_SLOTS];
    cp_u64 revision, writes;
    cp_u32 last_command;
};
struct cp_state {
    cp_u64 instance_generation;
    struct cp_hdmi_model hdmi;
    struct cp_dmm_state audio;
    struct cp_mp_state *mp;
    struct cp_imaging_state imaging;
    struct cp_imaging_bulk bulk4139;
    unsigned char unavailable_wire[332];
    unsigned unavailable_wire_bytes;
    struct {
        const struct cp_state *owner;
        cp_u64 generation, instance_generation, submitted, readback_bytes;
        unsigned queued, uncertain, bytes;
        unsigned char wire[2700], verified[2700];
    } bulk4063;
    struct cp_imaging_params params;
    struct cp_cec_state cec;
    struct cp_release_state release;
    struct cp_selector_state selector;
    struct cp_cold_normal cold;
    struct cp_resource lease;
    struct cp_actor owner;
    enum cp_phase phase;
    unsigned owner_bound, pending, quarantined, lease_published;
    unsigned display_enabled; /* Immutable after init; no shared display transaction state. */
    unsigned producers, borrowers;
    cp_u64 requests, replies, request_frees, rejected, synchronous_rejected;
    cp_u64 reply_frees, unknown, caller_retained, failures;
    struct cp_record last, first_failure, first_outside;
};
int cp_parameters_valid(int ui_only, const char *model, cp_u64 offset);
int cp_actor_equal(const struct cp_actor *, const struct cp_actor *);
int cp_initialize(struct cp_state *, const struct cp_resource *, cp_u64 offset,
                  const struct cp_ops *, void *);
int cp_refuse(struct cp_state *, const struct cp_actor *, int synchronous,
              cp_u32 qid, cp_u32 source, void *body, int size, int error);
/* Shared transaction ledger; service callers retain their own resource validation. */
void cp_record_start(struct cp_state *, struct cp_record *, const struct cp_actor *, int,
                     cp_u32, cp_u32, void *, int);
int cp_record_fail(struct cp_state *, struct cp_record *, int);
unsigned cp_imaging_unavailable_bytes(cp_u32 command);
int cp_imaging_unavailable(struct cp_state *,struct cp_record *,void *,const struct cp_ops *,void *);
int cp_endpoint_supported(const struct cp_state *, cp_u32 qid);
int cp_dispatch(struct cp_state *, const struct cp_actor *, int synchronous,
                cp_u32 qid, cp_u32 source, void *body, int size,
                const struct cp_ops *, void *);
#endif
