/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_VIRTUAL_KEY_PROTOCOL_H
#define A7M5_VIRTUAL_KEY_PROTOCOL_H
#include "abi.h"
enum vp_key_action { VP_CMD_INVALID, VP_CMD_TAP, VP_CMD_ON, VP_CMD_OFF, VP_CMD_SNAPSHOT, VP_CMD_QUIT };
struct vp_key_command { enum vp_key_action action; vp_u32 key; };
int vp_key_parse(char *line, struct vp_key_command *command);
int vp_key_parse_u64(const char *text, vp_u64 *value);
#endif
