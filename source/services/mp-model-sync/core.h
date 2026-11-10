/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_MP_MODEL_SYNC_CORE_H
#define A7M5_MP_MODEL_SYNC_CORE_H
#ifdef __KERNEL__
#include <linux/types.h>
#include <linux/string.h>
typedef u32 mps_u32;
typedef u64 mps_u64;
#else
#include <stdint.h>
#include <stddef.h>
#include <string.h>
typedef uint32_t mps_u32;
typedef uint64_t mps_u64;
#endif

#define MPS_QID 0x929009cfu
#define MPS_SOURCE 0x831f09d1u
#define MPS_DESTINATION 0x831f09d0u
#define MPS_CONTROL_QID 0x929009cdu
#define MPS_PRIMARY_SLOTS 15u
#define MPS_MAX_PAYLOAD 320u
#define MPS_POOL_BYTES 4096u
#define MPS_BAD (-1024)
#define MPS_UNKNOWN_STATE 0xffffu
#define MPS_PROFILE "mp-model-sync-source-slice-v1"
#define MPS_SPARSE_PROFILE "virtual-ui-sparse-models-v1"

enum mps_inventory_profile { MPS_SOURCE_INVENTORY = 1, MPS_VIRTUAL_UI_SPARSE = 2 };
enum mps_presence { MPS_SLOT_UNKNOWN, MPS_SLOT_ABSENT, MPS_SLOT_PRESENT, MPS_SLOT_UNREGISTERED };
enum mps_origin { MPS_OPAQUE, MPS_SCALAR_CONSTRUCTOR, MPS_SCALAR_WRITE, MPS_FUNCTIONAL_SOURCE };
enum mps_reason {
    MPS_STOP_NONE, MPS_STOP_ARGUMENT, MPS_STOP_OWNER, MPS_STOP_FRAMING,
    MPS_STOP_SOURCE_READ, MPS_STOP_SOURCE_CHANGED, MPS_STOP_INVENTORY,
    MPS_STOP_PAYLOAD, MPS_STOP_CONTROL, MPS_STOP_OVERFLOW
};
struct mps_identity { mps_u64 instance, generation, actor; };
struct mps_value {
    mps_u32 presence, bytes, origin, initialized;
    mps_u64 revision, resource;
    unsigned char payload[MPS_MAX_PAYLOAD];
};
struct mps_registry {
    struct mps_identity identity;
    mps_u64 revision;
    mps_u32 initialized, fullsync_flag, control_state, profile;
    struct mps_value slots[MPS_PRIMARY_SLOTS];
};
struct mps_stop {
    enum mps_reason reason;
    mps_u32 model, unknown_slots, missing_payloads, missing_control;
    mps_u32 required_bytes, published, request_retained;
};
/* Allocate outside the kernel stack; caller holds the same instance lock throughout. */
struct mps_workspace { struct mps_registry first, second; };
/* Domain validation belongs to the real source consumer (AP footprint contract).
 * A set bit means a byte was produced, not that an opaque/unknown enum is ready. */
struct mps_model_source {
    struct mps_identity identity;
    mps_u64 revision, resource;
    mps_u32 model, bytes;
    unsigned char known[MPS_MAX_PAYLOAD / 8];
    unsigned char payload[MPS_MAX_PAYLOAD];
};
struct mps_model_reader {
    int (*read)(void *context, unsigned model, struct mps_model_source *destination);
    void *context;
};
struct mps_model_workspace { struct mps_model_source first, second; };
struct mps_reader {
    int (*read)(void *context, struct mps_registry *destination);
    void *context;
};

unsigned mps_payload_size(unsigned model);
int mps_identity_equal(const struct mps_identity *, const struct mps_identity *);
/* registry must be zero-initialized; explicit owner identity, no global singleton. */
int mps_initialize(struct mps_registry *, const struct mps_identity *);
int mps_initialize_profile(struct mps_registry *, const struct mps_identity *,
                            enum mps_inventory_profile);
/* Source-backed scalar byte storage only. This is not a hardware gain/AE/flash producer. */
int mps_scalar_write(struct mps_registry *, const struct mps_identity *, unsigned model,
                     const void *payload, unsigned bytes);
int mps_readback(const struct mps_registry *, const struct mps_identity *, unsigned model,
                 struct mps_value *);
int mps_update_from_source(struct mps_registry *, const struct mps_identity *, unsigned model,
                           const struct mps_model_reader *, struct mps_model_workspace *,
                           struct mps_stop *);
/* Encodes coherent data only. CP7 must separately admit and execute the real control
 * transition, reply ownership and op3 transaction before publishing this buffer. */
int mps_encode_snapshot(const struct mps_identity *, const struct mps_reader *,
                         struct mps_workspace *, void *output, unsigned capacity,
                         unsigned *written, struct mps_stop *);
int mps_request_valid(mps_u32 qid, mps_u32 source, int sync,
                      const void *body, unsigned bytes);
/* Framing only: accepts a nonempty, ascending primary-record fragment; no AP completion. */
int mps_validate_records(const void *body, unsigned bytes, mps_u32 *model_mask);
int mps_read_twice(const struct mps_identity *, const struct mps_reader *,
                   struct mps_workspace *, struct mps_stop *);
/* Deliberately no full-sync publisher until opaque producers and op3 are implemented. */
int mps_fullsync_admit(const struct mps_registry *, const struct mps_identity *,
                       struct mps_stop *);
int mps_receive(const struct mps_identity *, mps_u32 qid, mps_u32 source, int sync,
                const void *body, unsigned bytes, const struct mps_reader *,
                struct mps_workspace *, struct mps_stop *);
#endif
