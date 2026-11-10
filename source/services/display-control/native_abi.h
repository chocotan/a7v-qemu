/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_DISPLAY_CONTROL_NATIVE_ABI_H
#define A7M5_DISPLAY_CONTROL_NATIVE_ABI_H
#include <linux/types.h>
#include "core.h"
struct dc_public_ops { int (*send)(u32,void *); int (*sync_send)(u32,void *); };
extern int osal_reg_public(const struct dc_public_ops *);
extern int osal_msg_size(void *);
extern u32 osal_get_msg_src(void *);
extern void osal_set_msg_src(void *,u32);
extern int osal_valloc_msg_wait(u32,void **,u32,int);
extern int osal_snd_msg(u32,void *);
extern int osal_free_msg(u32,void *);
extern int osal_stat_msgq(u32,struct dc_queue *);
/* A single already-registered public owner may route ONLY DC_QID here. */
extern int a7m5_display_control_send(u32,void *);
extern int a7m5_display_control_sync_send(u32,void *);
#endif
