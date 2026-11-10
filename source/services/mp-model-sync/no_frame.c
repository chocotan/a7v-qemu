/* SPDX-License-Identifier: GPL-2.0-only */
#include "no_frame.h"
#define NO_FRAME_INITIALIZED 0x4d503746u
int mps_no_frame_initialize(struct mps_no_frame *s, const struct mps_identity *id)
{
    struct mps_identity copy;
    if (!s || s->initialized || !mps_identity_equal(id, id)) return MPS_BAD;
    copy = *id; memset(s, 0, sizeof(*s)); s->identity = copy;
    s->resource = (mps_u64)(unsigned long)s; s->revision = 1;
    s->initialized = NO_FRAME_INITIALIZED;
    return 0;
}
int mps_no_frame_read(void *context, unsigned model, struct mps_model_source *out)
{
    const struct mps_no_frame *s = context;
    if (!s || !out || model != 7 || s->initialized != NO_FRAME_INITIALIZED ||
        !mps_identity_equal(&s->identity, &s->identity) || !s->revision ||
        s->resource != (mps_u64)(unsigned long)s || s->available_frames || s->held_buffers)
        return MPS_BAD;
    memset(out, 0, sizeof(*out)); out->identity = s->identity;
    out->revision = s->revision; out->resource = s->resource;
    out->model = 7; out->bytes = 8; out->known[0] = 0xff;
    /* Original AP +3de44/+1fe58: FFFFFFFF skips draw and handle retirement. */
    memset(out->payload, 0xff, 4);
    return 0;
}
