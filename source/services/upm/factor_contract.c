// SPDX-License-Identifier: GPL-2.0-only
#include "factor_contract.h"

void fc_init(struct fc_state *state, unsigned default_index)
{
    memset(state, 0, sizeof(*state));
    state->default_index = default_index < FC_SLOTS ? default_index : 0;
}

/* Original 0x22250: (raw-1) <= 2 selects slot raw-1, otherwise the kernel default. */
static unsigned fc_select(const struct fc_state *state, unsigned char raw, unsigned *written)
{
    if (raw >= 1 && raw <= FC_SLOTS) { *written = 1; return raw - 1u; }
    *written = 0;
    return state->default_index;
}

int fc_dispatch(struct fc_state *state, void *body, size_t bytes)
{
    unsigned char *raw = body;
    unsigned selection = 0, written = 0;
    bc_u32 command, *words = body;

    state->requests++;
    if (!body || bytes != FC_BYTES) {
        state->rejected++;
        return -EINVAL;
    }
    command = words[0];
    state->last_command = command;
    selection = fc_select(state, raw[28], &written);
    state->last_selection = selection;
    switch (command) {
    case FC_GET:
        state->gets++;
        memcpy(raw + 4, state->record[selection], FC_RECORD);
        break;
    case FC_SET:
    case FC_SET_EX:
        state->sets++;
        memcpy(state->record[selection], raw + 4, FC_RECORD);
        if (!written) state->default_written = 1;
        state->revision++;
        memcpy(raw + 4, state->record[selection], FC_RECORD);
        break;
    default:
        /* 0x9200011c and everything else: the original slot source is unknown here. */
        state->rejected++;
        return -EINVAL;
    }
    words[0] = command;                 /* original echoes the command word back */
    return 0;
}

void heat_init(struct heat_state *state)
{
    memset(state, 0, sizeof(*state));
}

int heat_dispatch(struct heat_state *state, void *body, size_t bytes)
{
    bc_u32 *words = body;
    bc_u32 command;
    unsigned index;

    state->requests++;
    if (!body || bytes != HEAT_BYTES) { state->rejected++; return -EINVAL; }
    command = words[0];
    state->last_command = command;
    switch (command) {
    case HEAT_GET:
        state->gets++;
        index = (unsigned)(words[1] & 0xffu);
        state->last_index = index;
        if (bytes >= 12)
            words[2] = index < HEAT_SLOTS ? state->table[index] : HEAT_UNKNOWN;
        break;
    case HEAT_GET_ALL:
        state->gets++;
        state->notifications_not_sent += HEAT_SLOTS;
        break;
    case HEAT_SET:
        state->sets++;
        index = (unsigned)(words[1] & 0xffu);
        state->last_index = index;
        if (index < HEAT_SLOTS && bytes >= 12) state->table[index] = words[2];
        state->revision++;
        state->notifications_not_sent += HEAT_SLOTS;
        break;
    default:
        state->rejected++;
        return -EINVAL;
    }
    return 0;
}

void fe_init(struct fe_state *state)
{
    memset(state, 0, sizeof(*state));
}

int fe_dispatch(struct fe_state *state, bc_u32 qid, void *body, size_t bytes)
{
    bc_u32 *words = body;
    bc_u32 command;

    state->requests++;
    if (!body || bytes < FE_BYTES_MIN || bytes > FE_BYTES_MAX ||
        (qid != FE_QID_LENS && qid != FE_QID_MSS)) {
        state->rejected++;
        return -EINVAL;
    }
    command = words[0];
    state->last_qid = qid;
    state->last_command = command;
    state->last_bytes = (bc_u32)bytes;
    switch (command) {
    case 0x920118u:
        /* mss interval/handle request: the original AP reads reply[0] as status and
         * reply[4..12) as an opaque handle. This model has no timer resource, so the
         * status is 0 and the handle stays 0 (the AP then simply re-requests later). */
        if (qid != FE_QID_MSS) { state->rejected++; return -EINVAL; }
        /* The AP re-requested twice with a zero handle and then raised
         * notify_model_system_error, so a zero handle is not accepted. This is an
         * explicit virtual handle for a timer resource this model does not have;
         * it is not evidence of the original MSS timer. */
        words[0] = 0;
        if (bytes >= 12) { words[1] = 0; words[2] = 0; }
        state->revision++;
        state->notifications_not_sent++;
        return 0;
    case 0x920111u:
    case 0x920112u:
    case 0x920113u:
    case 0x920202u:
        words[0] = command;                 /* original echoes the command word */
        state->revision++;
        state->notifications_not_sent++;
        return 0;
    default:
        state->rejected++;
        return -EINVAL;
    }
}
