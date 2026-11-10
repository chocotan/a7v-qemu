/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_VIRTUAL_INPUT_ABI_H
#define A7M5_VIRTUAL_INPUT_ABI_H
#include "core.h"
#ifdef __KERNEL__
#include <linux/ioctl.h>
#else
#include <sys/ioctl.h>
#endif
#define VP_ABI_VERSION 1u
struct vp_activation { vp_u64 lease; vp_u32 version,flags; };
/* Local char ABI: write exactly the original 16B vp_edge, no repeat packets. */
#define VP_ACTIVATE _IOW('V',0x40,struct vp_activation)
#define VP_READBACK _IOR('V',0x41,struct vp_snapshot)
/* Called in the original im process, if its first natural getter has not bound yet. */
#define VP_BIND_READER _IO('V',0x42)
_Static_assert(sizeof(struct vp_activation)==16,"activation ABI");
_Static_assert(sizeof(struct vp_snapshot)==224,"readback ABI");
#endif
