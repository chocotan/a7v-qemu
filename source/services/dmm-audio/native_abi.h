/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_DMM_AUDIO_NATIVE_ABI_H
#define A7M5_DMM_AUDIO_NATIVE_ABI_H
#include <linux/types.h>
#include "core.h"
/* Original public ABI has exactly two callbacks and only one global owner. */
struct da_public_ops { int (*send)(u32,void *); int (*sync_send)(u32,void *); };
extern int osal_msg_size(void *);
extern u32 osal_get_msg_src(void *);
extern void osal_set_msg_src(void *,u32);
extern int osal_valloc_msg_wait(u32,void **,u32,int);
extern int osal_snd_msg(u32,void *);
extern int osal_free_msg(u32,void *);
extern int osal_stat_msgq(u32,struct da_queue *);
/* Existing sole public owner routes DA_QID here. Never call osal_reg/unreg_public. */
int a7m5_dmm_audio_send(u32,void *);
int a7m5_dmm_audio_sync_send(u32,void *);
int a7m5_dmm_audio_claim(struct da_lease *);
int a7m5_dmm_audio_read(const struct da_lease *,u64,void *,size_t);
int a7m5_dmm_audio_write(const struct da_lease *,u64,const void *,size_t);
int a7m5_dmm_audio_release_unpublished(const struct da_lease *);
#endif
