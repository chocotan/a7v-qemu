#ifdef __KERNEL__
#include <linux/string.h>
#else
#include <string.h>
#endif
#include "fields.h"

static unsigned size_of(unsigned c)
{
    switch(c) {
    case 0x11f:case 0x131:return 16;
    case 0x120:case 0x15e:case 0x405:return 14;
    case 0x164:case 0x401:case 0x408:case 0x406:case 0x40a:case 0x41e:return 10;
    case 0x111:case 0x161:return 36;
    case 0x404:case 0x409:case 0x15a:case 0x169:return 12;
    case 0x128:return 20;
    default:return 0;
    }
}
int dc_fields_owned(unsigned c) { return size_of(c)!=0; }
static void put(struct dc_field_bank *b,unsigned offset,const unsigned char *p,unsigned read,unsigned width)
{
    unsigned i;
    for(i=0;i<width;i++) { b->value[offset+i]=i<read?p[i]:0;b->known[offset+i]=1; }
}
static void words(struct dc_field_bank *b,unsigned offset,const unsigned char *p,unsigned count)
{
    unsigned i;
    for(i=0;i<count;i++)put(b,offset+i*4,p+i,1,4);
}
static void apply(struct dc_field_bank *b,unsigned c,const unsigned char *p)
{
    unsigned i,offset;
    switch(c) {
    case 0x11f:words(b,0x430,p+8,6);put(b,0x42c,p+14,1,4);break;
    case 0x120:words(b,0x448,p+8,6);break;
    case 0x164:put(b,0x4ec,p+8,1,4);break;
    case 0x111:
        put(b,0x184,p+12,1,4);put(b,0x188,p+16,4,4);put(b,0x428,p+32,1,4);
        if(p[20]==1 || p[20]==2) {
            put(b,0x41c,p+20,1,4);put(b,0x420,p+24,4,4);put(b,0x424,p+28,4,4);
        }
        break;
    case 0x15e:words(b,0x464,p+8,5);break;
    case 0x161:
        words(b,0x484,p+8,2);
        for(i=0;i<6;i++)put(b,0x48c+i*4,p+12+i*4,4,4);
        break;
    case 0x404:put(b,0x32c,p+8,4,4);break;
    case 0x409:put(b,0x360,p+8,4,4);break;
    case 0x401:put(b,0x324,p+8,1,4);break;
    case 0x408:put(b,0x35c,p+8,1,4);break;
    case 0x405:
        if(p[8]<=7)for(i=0;i<5;i++)put(b,0x330+i*8+p[8],p+9+i,1,1);
        break;
    case 0x406:put(b,0x358,p+8,2,2);break;
    case 0x40a:put(b,0x364,p+8,1,4);break;
    case 0x41e:put(b,0x374,p+8,1,4);break;
    case 0x131:
        offset=(unsigned)p[8]|p[9]|p[10]|p[11];
        if(offset) { put(b,0x478,p+8,4,4);put(b,0x47c,p+12,1,1); }
        break;
    case 0x15a:
        offset=(unsigned)p[8]|p[9]|p[10]|p[11];
        if(offset)put(b,0x480,p+8,4,4);
        break;
    case 0x128:
        put(b,0x1a4,p+8,1,4);put(b,0x1a8,p+9,1,1);put(b,0x1ac,p+12,4,4);
        put(b,0x1b0,p+16,1,4);put(b,0x1b4,p+17,1,1);put(b,0x1b6,p+18,2,2);break;
    case 0x169:words(b,0x4f8,p+8,4);break;
    }
}
int dc_fields_stage(struct dc_fields *s,unsigned c,const unsigned char *p,unsigned n,struct dc_field_tx *t)
{
    if(!s || !p || !t || s->pending || s->active>1 || s->revision==~0u ||
       !size_of(c) || n!=size_of(c) || p[0]!=0x0d || p[1]!=0x20 ||
       ((unsigned)p[2]|((unsigned)p[3]<<8))!=c ||
       ((unsigned)p[4]|((unsigned)p[5]<<8))!=n || p[6]!=1 || p[7]!=0x80)return -1;
    t->active=s->active;t->revision=s->revision;t->prepared=1;s->pending=1;
    s->expected=s->bank[s->active];apply(&s->expected,c,p);
    s->bank[1-s->active]=s->expected;
    return 0;
}
int dc_fields_verify(const struct dc_fields *s,const struct dc_field_tx *t)
{
    if(!s || !t || !t->prepared || !s->pending || t->active>1 ||
       s->active!=1-t->active || s->revision!=t->revision+1 ||
       memcmp(&s->bank[s->active],&s->expected,sizeof s->expected))return -1;
    return 0;
}
int dc_fields_commit(struct dc_fields *s,const struct dc_field_tx *t)
{
    if(!s || !t || !t->prepared || !s->pending || t->active>1 ||
       s->active!=t->active || s->revision!=t->revision ||
       memcmp(&s->bank[1-t->active],&s->expected,sizeof s->expected))return -1;
    s->active=1-t->active;s->revision++;
    return dc_fields_verify(s,t);
}
int dc_fields_finish(struct dc_fields *s,const struct dc_field_tx *t,int rollback)
{
    if(!s || !t || !t->prepared || !s->pending || t->active>1 ||
       (s->active!=t->active && s->active!=1-t->active))return -1;
    if(rollback) { s->active=t->active;s->revision=t->revision; }
    else if(dc_fields_verify(s,t))return -1;
    s->pending=0;return 0;
}
