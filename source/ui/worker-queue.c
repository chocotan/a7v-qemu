#include "worker-queue.h"
#include <string.h>
static uint32_t word(const void *p) { uint32_t value; memcpy(&value,p,4); return value; }
static uint64_t wide(const void *p) { uint64_t value; memcpy(&value,p,8); return value; }
int a7m5_ui_encode_panel_output(void *body,size_t bytes)
{
    if(!body || bytes!=A7M5_UI_PANEL_PACKET_BYTES) return 5;
    unsigned char packet[A7M5_UI_PANEL_PACKET_BYTES]={1,0,0,0};
    /* Explicit virtual panel0; original19328 consumes these flags and raster words. */
    packet[4]=packet[5]=1;
    packet[12]=0x80; packet[13]=2; packet[14]=0xe0; packet[15]=1;
    memcpy(body,packet,sizeof packet);
    return 0;
}
int a7m5_ui_decode_draw(uint32_t queue,uint32_t original_source,const void *body,size_t bytes,
                       struct a7m5_ui_draw *out)
{
    static const size_t sizes[8]={0x38,0x90,0x90,0xf0,0x18,0,0,0x318};
    if((queue!=A7M5_UI_DRAW_QUEUE && queue!=A7M5_UI_DRAW_QUEUE+1) || original_source!=queue || !body || !out ||
       bytes<16 || bytes>A7M5_UI_DRAW_MAX) return 5;
    const unsigned char *raw=body;
    uint32_t operation=word(raw),source=word(raw+8);
    if(operation==6) {
        if(bytes!=48 || word(raw+4)) return 5;
        uint64_t base=wide(raw+8),span=wide(raw+40);
        uint32_t width=word(raw+24),height=word(raw+28),stride=word(raw+32);
        if(!base || wide(raw+16) || !width || width>8192 || !height || height>8192 ||
           stride<width || stride>16384 || span!=(uint64_t)stride*height*2 ||
           span>0x4000000 || base>UINT64_MAX-span) return 5;
        *out=(struct a7m5_ui_draw){6,0,0,raw+8,40};
        return 0;
    }
    if(operation>=8 || !sizes[operation] || bytes!=16+sizes[operation] || word(raw+12) ||
       (source && ((source>>16)!=0x8082 || (source&0x8000) || !(source&0x7fff) || source==A7M5_UI_DRAW_QUEUE || source==A7M5_UI_DRAW_QUEUE+1)))
        return 5;
    *out=(struct a7m5_ui_draw){operation,word(raw+4),source,raw+16,sizes[operation]};
    return 0;
}
