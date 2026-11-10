/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_MP_MODEL_SYNC_NATIVE_ADAPTER_H
#define A7M5_MP_MODEL_SYNC_NATIVE_ADAPTER_H
#include "core.h"
/* CP7 owns the sole public table, actor/exec/mm lease and per-instance serialization.
 * Pass its actual owned registry, not a copy or a raw CP virtual address. */
int a7m5_mp_model_sync_send(struct mps_registry *, const struct mps_identity *,
                           struct mps_workspace *, mps_u32 qid, void *original_body,
                           struct mps_stop *);
int a7m5_mp_model_sync_sync_send(mps_u32 qid, void *original_body, struct mps_stop *);
#endif
