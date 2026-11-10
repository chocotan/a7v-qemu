#ifndef A7M5_UI_WORKER_QUEUE_H
#define A7M5_UI_WORKER_QUEUE_H
#include <stddef.h>
#include <stdint.h>
#define A7M5_UI_QUEUE_PROFILE "software-owned-queue-v1"
#define A7M5_UI_PANEL_PROFILE "software-owned-queue-panel640-v2"
#define A7M5_UI_DUAL_PROFILE "software-dual-gpe-panel640-v3"
#define A7M5_UI_PANEL_SOURCE UINT32_C(0x9080003b)
#define A7M5_UI_PANEL_QUEUE UINT32_C(0x828809be)
#define A7M5_UI_PANEL_PACKET_BYTES 256u
#define A7M5_UI_DRAW_QUEUE UINT32_C(0x80820884)
#define A7M5_UI_DRAW_MAX (16+0x318)
struct a7m5_ui_draw {
    uint32_t operation,sequence,source;
    const void *parameters;
    size_t bytes;
};
int a7m5_ui_decode_draw(uint32_t queue,uint32_t original_source,const void *,size_t,struct a7m5_ui_draw *);
int a7m5_ui_encode_panel_output(void *,size_t);
#endif
