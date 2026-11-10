/* SPDX-License-Identifier: GPL-2.0-only */
#include "native_adapter.h"

extern int osal_msg_size(void *);
extern mps_u32 osal_get_msg_src(void *);

static int read_owned(void *context, struct mps_registry *out)
{
    if (!context || !out) return MPS_BAD;
    memcpy(out, context, sizeof(*out));
    return 0;
}

int a7m5_mp_model_sync_send(struct mps_registry *registry, const struct mps_identity *actor,
                           struct mps_workspace *work, mps_u32 qid, void *body,
                           struct mps_stop *stop)
{
    struct mps_reader reader = { read_owned, registry };
    int bytes;
    if (!stop) return MPS_BAD;
    memset(stop, 0, sizeof(*stop));
    stop->request_retained = 1;
    if (qid != MPS_QID || !body) {
        stop->reason = MPS_STOP_FRAMING;
        return MPS_BAD;
    }
    bytes = osal_msg_size(body);
    if (bytes != 8) {
        stop->reason = MPS_STOP_FRAMING;
        return MPS_BAD;
    }
    /* Source and size come from the same original allocator body. Never body-16. */
    return mps_receive(actor, qid, osal_get_msg_src(body), 0, body, (unsigned)bytes,
                       &reader, work, stop);
}

int a7m5_mp_model_sync_sync_send(mps_u32 qid, void *body, struct mps_stop *stop)
{
    (void)qid;
    (void)body;
    if (stop) {
        memset(stop, 0, sizeof(*stop));
        stop->reason = MPS_STOP_FRAMING;
        stop->request_retained = 1;
    }
    return MPS_BAD;
}
