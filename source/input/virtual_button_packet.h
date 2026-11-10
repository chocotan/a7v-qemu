#ifndef M5_VIRTUAL_BUTTON_PACKET_H
#define M5_VIRTUAL_BUTTON_PACKET_H
#include "input_abi.h"

/* Local functional-button contract, not a Sony physical sampling model. */
static inline int m5_virtual_button_packet(struct m5_infra_input_event32 *out,
                                          uint32_t original_code, int pressed)
{
    if (!out || (pressed != 0 && pressed != 1))
        return -1;
    switch (original_code) {
    case 0x1ab: /* MENU */
    case 0x1ac: /* ENTER */
    case 0x003: /* UP */
    case 0x030: /* DOWN */
    case 0x015: /* LEFT */
    case 0x1af: /* RIGHT */
        break;
    default:
        return -1;
    }
    *out = (struct m5_infra_input_event32){
        .event_code = original_code,
        .status = pressed,
    };
    return 0;
}
#endif
