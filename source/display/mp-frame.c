#include "mp-frame.h"
#include <string.h>
static uint16_t u16(const void *p) { uint16_t v; memcpy(&v,p,2); return v; }
static uint32_t u32(const void *p) { uint32_t v; memcpy(&v,p,4); return v; }
static uint64_t u64(const void *p) { uint64_t v; memcpy(&v,p,8); return v; }
int mp_frame_decode(uint32_t queue,uint32_t source,const void *body,size_t bytes,
                    const struct mp_frame_resource *resources,size_t count,struct mp_frame_plan *out)
{
    if(queue!=MP_FRAME_QUEUE || source!=MP_FRAME_SOURCE || !body || bytes!=MP_FRAME_BYTES ||
       !resources || count!=2 || !out) return 5;
    const unsigned char *p=body;
    if(u32(p)!=0x1100 || !u32(p+4) || u32(p+8) || p[0x14] || p[0x15] || p[0x16] || p[0x17] ||
       u32(p+0x878)!=0x834 || p[0x87c] || p[0x18]>1 || p[0x19] || p[0x1a]!=1 || p[0x1b] ||
       u16(p+0x20)!=640 || u16(p+0x22)!=480 || u16(p+0x28)!=640 || u16(p+0x2a)!=480)
        return 5;
    const struct mp_frame_resource *match=NULL;
    for(size_t i=0;i<count;i++) if(u32(resources[i].space+8)==u32(p+4)) {
        if(match) return 5;
        match=resources+i;
    }
    if(!match || !match->owner || !match->bitmap || u32(match->space) || !u32(match->space+4)) return 5;
    const unsigned char *b=match->descriptor;
    uint64_t physical=u64(b+8),span=u64(b+16);
    if(u64(b)!=match->owner || !physical || physical!=u64(match->space+16) || span!=640u*480u*2u ||
       span>u64(match->space+24) || physical>UINT64_MAX-span || u32(b+24) ||
       u16(b+28)!=640 || u16(b+30)!=480 || u16(b+32)!=640 || u16(b+34)!=480 ||
       u16(b+36) || u16(b+38) || u16(b+40)!=640 || u16(b+42)!=480) return 5;
    struct mp_frame_plan plan={0};
    plan.pixels=(struct fc_pixels){match->bitmap,physical,span,640,480,640,1};
    plan.unit=u32(p+4); plan.sequence=u32(p+12); plan.layout=u32(p+16);
    plan.completion[0]=1; plan.completion[1]=0x11;
    memcpy(plan.completion+4,p+12,4); memcpy(plan.completion+8,p+16,4);
    *out=plan;
    return 0;
}
