/* SPDX-License-Identifier: GPL-2.0-only */
/* Explicit virtual power-factor store for the original UPM sync channel.
 *
 * Original contract (runtime/prepared/root/usr/kmod/upm.ko, not this model):
 *   k_upm_init_battery registers 0x809243d8 with osal_reg_sync_msg_queue_cb
 *   (relocs .text+0x22250 at file offset 0x24738/0x24740); the handler at
 *   0x22250 dispatches on body+0:
 *     0x92000111  GET     -> reply body+4.. 68-byte factor record, body+0 echoed
 *     0x92000112  SET     -> store body+4.., reply record, body+0 echoed
 *     0x92000113  SET_EX  -> same as SET with the extended loop
 *     0x9200011c  stored snapshot (NOT modelled here: unknown slot source)
 *   selection: upm.ko reads body[28]; raw 1..3 maps to slot 0..2, anything else
 *   falls back to its own default slot. The record bytes are hardware/CP factors;
 *   this model only keeps what the original AP itself stored, and starts empty.
 * Unknown commands and sizes are rejected instead of answered with a guess.
 */
#ifndef M5_UPM_FACTOR_CONTRACT_H
#define M5_UPM_FACTOR_CONTRACT_H
#include "battery_contract.h"

#define FC_QID 0x809243d8u
#define FC_BYTES 72u
#define FC_RECORD (FC_BYTES - 4u)
#define FC_SLOTS 3u

#define FC_GET 0x920111u
#define FC_SET 0x920112u
#define FC_SET_EX 0x920113u

struct fc_state {
    unsigned char record[FC_SLOTS][FC_RECORD];
    unsigned revision, default_index, default_written;
    bc_u64 requests, gets, sets, rejected;
    bc_u32 last_command, last_selection;
};

void fc_init(struct fc_state *, unsigned default_index);
/* Body is the borrowed OSAL message: the reply words are written in place. */
int fc_dispatch(struct fc_state *, void *body, size_t bytes);

/* Thermal table channel 0x80924223 (original upm.ko .text+0x1e640, registered by
 * k_upm_init_tsk_heat). The original replies from a nine entry u32 table and, for
 * GET_ALL/SET, also sends nine 16B async notifications with {command,index,value,0}.
 * This model keeps the table virtual (zero until the original AP writes it) and does
 * not send those notifications: the original AP step only consumes the sync result. */
#define HEAT_QID 0x80924223u
#define HEAT_BYTES 8u
#define HEAT_SLOTS 9u
#define HEAT_GET 0x920111u
#define HEAT_GET_ALL 0x920112u
#define HEAT_SET 0x920113u
#define HEAT_UNKNOWN 0xffu

struct heat_state {
    bc_u32 table[HEAT_SLOTS];
    unsigned revision;
    bc_u64 requests, gets, sets, rejected;
    bc_u32 last_command, last_index;
    unsigned notifications_not_sent;
};

void heat_init(struct heat_state *);
int heat_dispatch(struct heat_state *, void *body, size_t bytes);

/* Two further original UPM sync channels the boot sequence uses. The original
 * upm.ko handlers (0x809245dc -> .text+0xc480, 0x80924220 -> .text+0x22d8) answer the
 * sync call with 0 and deliver their data with a separate 8B/16B async notification.
 * This model answers the sync call (the only thing the original AP step consumes) and
 * records the request; it does NOT send those notifications. */
#define FE_QID_LENS 0x809245dcu
#define FE_QID_MSS 0x80924220u
#define FE_BYTES_MIN 8u
#define FE_BYTES_MAX 16u

struct fe_state {
    bc_u64 requests, rejected;
    bc_u32 last_qid, last_command, last_bytes;
    unsigned revision, notifications_not_sent;
};

void fe_init(struct fe_state *);
int fe_dispatch(struct fe_state *, bc_u32 qid, void *body, size_t bytes);
#endif
