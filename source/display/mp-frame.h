#ifndef A7M5_MP_FRAME_H
#define A7M5_MP_FRAME_H
#include "frame_consumer.h"
#define MP_FRAME_PROFILE "software-mp-scanout640-v1"
#define MP_FRAME_QUEUE UINT32_C(0x828009b6)
#define MP_FRAME_SOURCE UINT32_C(0x828809bd)
#define MP_FRAME_BYTES 0x880u
struct mp_frame_resource {
    uintptr_t owner,bitmap;
    unsigned char space[0x28],descriptor[0x30];
};
struct mp_frame_plan {
    struct fc_pixels pixels;
    uint32_t unit,sequence,layout;
    unsigned char completion[16];
};
int mp_frame_decode(uint32_t queue,uint32_t source,const void *,size_t,
                    const struct mp_frame_resource *,size_t,struct mp_frame_plan *);
#endif
