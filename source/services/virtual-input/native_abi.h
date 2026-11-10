/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_VIRTUAL_INPUT_NATIVE_ABI_H
#define A7M5_VIRTUAL_INPUT_NATIVE_ABI_H
#include <linux/types.h>
/* The global public table is already owned by CP; do not replace/register it here. */
struct vp_public_ops { int (*send)(u32,void *); int (*sync_send)(u32,void *); };
extern int osal_reg_public(const struct vp_public_ops *);
typedef void (*vp_osal_callback)(void *,void *);
extern int osal_reg_sync_msg_queue_cb(u32,void **,vp_osal_callback,void *);
struct vp_queue_status { u32 queued,async,broadcast,sync; };
extern int osal_stat_msgq(u32,struct vp_queue_status *);
extern int osal_msg_size(void *);
extern u32 osal_get_msg_src(void *);
extern int osal_valloc_msg_wait(u32,void **,u32,int);
extern void osal_set_msg_src(void *,u32);
extern int osal_snd_msg(u32,void *);
extern int osal_free_msg(u32,void *);
#endif
