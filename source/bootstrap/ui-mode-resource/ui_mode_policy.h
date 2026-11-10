/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_UI_MODE_POLICY_H
#define A7M5_UI_MODE_POLICY_H

#ifdef __KERNEL__
#include <linux/errno.h>
#include <linux/string.h>
#else
#include <errno.h>
#include <string.h>
#endif

#define A7M5_UI_MODEL "A7M5 isolated QEMU bring-up"
#define A7M5_UI_MODE_ID 0x0051000fU

static inline int a7m5_ui_profile_check(int enabled, const char *model)
{
	if (enabled != 1)
		return -EPERM;
	if (!model || strcmp(model, A7M5_UI_MODEL))
		return -ENODEV;
	return 0;
}

static inline int a7m5_ui_mode_datasize(unsigned int id)
{
	return id == A7M5_UI_MODE_ID ? 1 : -ENODATA;
}

static inline int a7m5_ui_mode_read(unsigned int id, void *output)
{
	if (id != A7M5_UI_MODE_ID)
		return -ENODATA;
	if (!output)
		return -EINVAL;
	/* Explicit virtual UI policy: skip SSBI, not a Sony factory or bank value. */
	*(unsigned char *)output = 0;
	return 1;
}

#endif
