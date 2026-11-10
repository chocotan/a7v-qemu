// SPDX-License-Identifier: GPL-2.0-only
#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>

#include "ui_mode_policy.h"

int main(void)
{
	unsigned char bytes[3];
	const unsigned int unknown[] = {0, 1, 0x51000eU, 0x510010U, 0xfa0132U, 0xfa006eU, UINT_MAX};
	const int disabled[] = {INT_MIN, -1, 0, 2, INT_MAX};
	unsigned int i, value;

	assert(a7m5_ui_profile_check(1, A7M5_UI_MODEL) == 0);
	for (i = 0; i < sizeof(disabled) / sizeof(disabled[0]); ++i) {
		assert(a7m5_ui_profile_check(disabled[i], A7M5_UI_MODEL) == -EPERM);
		assert(a7m5_ui_profile_check(disabled[i], NULL) == -EPERM);
	}
	assert(a7m5_ui_profile_check(1, NULL) == -ENODEV);
	assert(a7m5_ui_profile_check(1, "") == -ENODEV);
	assert(a7m5_ui_profile_check(1, "A7M5 isolated QEMU bring-up ") == -ENODEV);
	assert(a7m5_ui_profile_check(1, "a7m5 isolated QEMU bring-up") == -ENODEV);
	assert(a7m5_ui_mode_datasize(A7M5_UI_MODE_ID) == 1);
	assert(a7m5_ui_mode_read(A7M5_UI_MODE_ID, NULL) == -EINVAL);
	for (value = 0; value < 256; ++value) {
		bytes[0] = (unsigned char)value;
		bytes[1] = (unsigned char)(value ^ 0x5aU);
		bytes[2] = (unsigned char)(value ^ 0xffU);
		assert(a7m5_ui_mode_read(A7M5_UI_MODE_ID, bytes + 1) == 1);
		assert(bytes[0] == (unsigned char)value);
		assert(bytes[1] == 0);
		assert(bytes[2] == (unsigned char)(value ^ 0xffU));
		for (i = 0; i < sizeof(unknown) / sizeof(unknown[0]); ++i) {
			bytes[1] = (unsigned char)(value ^ 0x5aU);
			assert(a7m5_ui_mode_datasize(unknown[i]) == -ENODATA);
			assert(a7m5_ui_mode_read(unknown[i], bytes + 1) == -ENODATA);
			assert(bytes[0] == (unsigned char)value);
			assert(bytes[1] == (unsigned char)(value ^ 0x5aU));
			assert(bytes[2] == (unsigned char)(value ^ 0xffU));
			assert(a7m5_ui_mode_read(unknown[i], NULL) == -ENODATA);
			assert(a7m5_ui_mode_read(unknown[i], (void *)(uintptr_t)1) == -ENODATA);
		}
	}
	puts("PASS: v2 explicit profile, exact model, read byte count, datasize/errors, unknown ulogio IDs, byte and neighbor preservation");
	return 0;
}
