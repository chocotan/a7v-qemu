/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_CP_MP_STATE_H
#define A7M5_CP_MP_STATE_H
#include "core.h"
#include "mp-model-sync/no_frame.h"
#define CP_MP_UPDATE_BYTES 784u
#define CP_MP_UPDATE_DECLARED_BYTES 776u
#define CP_MP_UPDATE_SOURCE 0xa5a5a5a5u
#define CP_MP_UPDATE_DESTINATION 0x932009d2u
struct cp_mp_update {
    unsigned char wire[CP_MP_UPDATE_BYTES];
    cp_u64 received, committed, copied_records, consumer_returns;
    unsigned bytes, records_consumed, active;
    int metadata_rc, readback_rc;
};
struct cp_mp_record {
    struct cp_record external;
    cp_u64 internal_pointer, registry_revision, control_revision_before, control_revision_after;
    cp_u32 internal_source, model_mask, flag_before, flag_after, state_before, state_after;
    int internal_size, internal_allocate_rc, internal_free_rc, metadata_rc;
    int preflight_rc, control_rc, control_readback_rc;
    enum cp_owner internal_owner;
    unsigned internal_enqueued, direct_consumer, allocation_uncertain;
    int queue_native_rc;
};
struct cp_mp_state {
    const struct cp_state *parent;
    struct cp_resource lease;
    struct cp_actor actor;
    struct mps_identity identity;
    struct mpc_owner control_owner;
    struct mps_registry registry, frozen;
    struct mps_workspace work;
    struct mps_model_workspace model_work;
    struct mps_no_frame no_frame;
    struct mpc_control control;
    struct cp_mp_update update;
    cp_u64 participant_known, participant_registered;
    unsigned char snapshot[MPS_POOL_BYTES], readback[MPS_POOL_BYTES];
    unsigned enabled, bound, pending, quarantined;
    cp_u32 boot_byte;
    cp_u64 requests, replies, request_frees, internal_frees, reply_frees, rejected;
    struct cp_mp_record last, first_failure;
};
#endif
