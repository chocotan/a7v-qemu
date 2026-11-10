/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_MP_NO_FRAME_H
#define A7M5_MP_NO_FRAME_H
#include "core.h"
/* Explicit virtual producer with no CMOS frames or held focus-map buffers. */
struct mps_no_frame {
    struct mps_identity identity;
    mps_u64 resource, revision;
    mps_u32 initialized, available_frames, held_buffers;
};
int mps_no_frame_initialize(struct mps_no_frame *, const struct mps_identity *);
int mps_no_frame_read(void *, unsigned, struct mps_model_source *);
#endif
