/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef M5_UPM_NATIVE_ABI_H
#define M5_UPM_NATIVE_ABI_H
#include "../kikilog/native_abi.h"
/* Same pinned original osal_uipc.ko: .text+0x411c, ordinary __ksymtab export. */
extern int osal_snd_msg(u32 qid, void *body);
#endif
