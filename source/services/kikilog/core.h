/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef M5_KIKILOG_CORE_H
#define M5_KIKILOG_CORE_H
#ifdef __KERNEL__
#include <linux/types.h>
#include <linux/errno.h>
#include <linux/string.h>
typedef u8 kl_u8; typedef u32 kl_u32; typedef u64 kl_u64;
#else
#include <stdint.h>
#include <errno.h>
#include <string.h>
typedef uint8_t kl_u8; typedef uint32_t kl_u32; typedef uint64_t kl_u64;
#endif
#define KL_RAW_BYTES 0x203fd0U
#define KL_RECORDS 256U
#define KL_PENDING 128U
#define KL_TIMERS 16U
#define KL_INIT 0x80044a21U
#define KL_NOTIFY 0x80044a10U
#define KL_UNNOTIFY 0x80044a19U
#define KL_SIZE 0x80084a11U
#define KL_READ 0x80084a13U
#define KL_FINISH 0x80044a1eU
struct kl_record { kl_u8 input[20]; kl_u64 sequence, time_ms, elapsed_ms; };
struct kl_timer { kl_u32 key; int active; kl_u64 start_ms, elapsed_ms; };
struct kl_core {
    kl_u8 *raw, *snapshot;
    kl_u64 owner, epoch, export_owner, sequence, last_ms;
    kl_u32 qid, records, pending_head, pending_count, delivered, rejected;
    int initialized, inflight, last_error;
    struct kl_record record[KL_RECORDS];
    kl_u8 pending[KL_PENDING][12];
    struct kl_timer timer[KL_TIMERS];
};
void kl_setup(struct kl_core *, kl_u8 *, kl_u8 *);
int kl_open(struct kl_core *, kl_u64);
int kl_initialize(struct kl_core *, kl_u64, kl_u64);
int kl_close(struct kl_core *, kl_u64, kl_u64);
int kl_advance(struct kl_core *, kl_u64);
int kl_ingest(struct kl_core *, const void *, unsigned, kl_u64);
int kl_register(struct kl_core *, kl_u64, kl_u32, int);
int kl_unregister(struct kl_core *, kl_u64);
int kl_notify_begin(struct kl_core *, kl_u64, kl_u8 [12]);
int kl_notify_end(struct kl_core *, kl_u64, int);
int kl_export(struct kl_core *, kl_u64, kl_u32, kl_u32, const kl_u8 **, kl_u32 *);
int kl_finish(struct kl_core *, kl_u64);
int kl_known_command(kl_u32);
#endif
