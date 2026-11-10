/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef M5_SETUP_NATIVE_ABI_H
#define M5_SETUP_NATIVE_ABI_H
#ifdef __KERNEL__
#include "ui-setup.h"
#include <linux/ioctl.h>
#else
#include "../../bootstrap/ui-setup.h"
#include <sys/ioctl.h>
#endif
#define M5_SETUP_DEVICE "/dev/a7m5-ui-setup"
#define M5_SETUP_ABI 1U
#define M5_SETUP_SOURCE 0U
#define M5_SETUP_SONY_ERROR (-1024)
enum m5_setup_operation { M5_SETUP_SIZE=1, M5_SETUP_READ, M5_SETUP_WRITE,
                          M5_SETUP_CLOCK_BEGIN, M5_SETUP_CLOCK_END,
                          M5_SETUP_MEDIA_READ };
/* Pointer-free ABI, identical in the AArch64 module and the monitor. */
struct m5_setup_request {
    m5_setup_u32 version, operation, id, bytes;
    m5_setup_u64 generation;
    m5_setup_u32 qid, source;
    m5_setup_u8 data[32];
    int result;
    m5_setup_u32 reserved;
};
#define M5_SETUP_IOCTL _IOWR('U', 0x51, struct m5_setup_request)
struct m5_setup_actor {
    m5_setup_u64 leader, mm, start, boot, exec, thread_start;
    m5_setup_u32 tgid, tid;
};
struct m5_setup_native {
    struct m5_ui_setup setup;
    struct m5_setup_actor owner;
    m5_setup_u64 locale_reads, locale_writes;
    m5_setup_u64 media_reads, media_bytes;
    unsigned bound, fatal;
};
int m5_setup_actor_equal(const struct m5_setup_actor *, const struct m5_setup_actor *);
int m5_setup_bind(struct m5_setup_native *, const struct m5_setup_actor *, int original_im);
int m5_setup_backup(struct m5_setup_native *, struct m5_setup_request *);
/* Caller supplies transport-observed length/source; body is borrowed payload only. */
int m5_setup_clock(struct m5_setup_native *, const struct m5_setup_actor *,
                   m5_setup_u32 qid, m5_setup_u32 source, void *, size_t bytes,
                   const struct m5_setup_request *admission);
#ifdef __KERNEL__
struct m5_setup_queue { u32 queued, async, broadcast, sync; };
extern int osal_reg_sync_msg_queue_cb(u32, void **, void (*)(void *,void *), void *);
extern int osal_reg_msg_queue_cb(u32,void **,void (*)(void *,void *),void *);
extern int osal_valloc_msg_wait(u32,void **,u32,int);
extern int osal_snd_msg(u32,void *);
extern int osal_free_msg(u32,void *);
extern void osal_set_msg_src(void *,u32);
extern int osal_stat_msgq(u32, struct m5_setup_queue *);
extern int osal_msg_size(void *);
extern u32 osal_get_msg_src(void *);
#endif
#endif
