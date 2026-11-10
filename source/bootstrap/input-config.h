/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_INPUT_CONFIG_H
#define A7M5_INPUT_CONFIG_H
#include <stddef.h>
#include <stdint.h>
#define A7M5_INPUT_CONFIG_ID UINT32_C(0x007a0001)
#define A7M5_INPUT_CONFIG_BYTES 416u
#define A7M5_INPUT_CONFIG_PROFILE "virtual-six-tact-resident-v1"
/* Explicit profile only. Unknown profile/ID fails without touching the output. */
int a7m5_input_config_size(const char *profile,uint32_t id);
/* Matches original Backup_read: no capacity argument; returns bytes copied. */
int a7m5_input_config_read(const char *profile,uint32_t id,void *output);
int a7m5_input_config_copy(const char *profile,uint32_t id,void *output,size_t capacity);
uint32_t a7m5_input_config_status_qid(void);
#endif
