/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef M5_KIKILOG_NATIVE_ABI_H
#define M5_KIKILOG_NATIVE_ABI_H
#include <linux/types.h>
typedef void (*osal_callback)(void *body, void *context);
/* Original 5.15.179 module machine ABI; callback bodies are borrowed. */
extern int osal_reg_msg_queue_cb(u32, void **, osal_callback, void *);
extern int osal_reg_sync_msg_queue_cb(u32, void **, osal_callback, void *);
extern int osal_unreg_msg_queue_cb(u32, void *);
extern int osal_msg_size(void *);
extern void osal_set_msg_src(void *, u32);
extern u32 osal_get_msg_src(void *);
extern int osal_valloc_msg_wait(u32, void **, u32, int);
extern int osal_snd_sync_msg(u32, void *);
extern int osal_free_msg(u32, void *);
struct osal_queue_status { u32 queued, async_callbacks, broadcast, sync_callback; };
extern int osal_stat_msgq(u32, struct osal_queue_status *);
#endif
