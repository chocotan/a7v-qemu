/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_VIRTUAL_INPUT_KEYS_H
#define A7M5_VIRTUAL_INPUT_KEYS_H
/* Original AP table: physical == logical; condition 0x7ffffffe. */
#define VP_KEY_ROWS(X) \
    X(UP,    0x00000003u) \
    X(LEFT,  0x00000015u) \
    X(DOWN,  0x00000030u) \
    X(MENU,  0x000001abu) \
    X(ENTER, 0x000001acu) \
    X(RIGHT, 0x000001afu)
#define VP_KEY_COUNT 6u
#define VP_PROFILE "virtual-six-tact-resident-v1"
#endif
