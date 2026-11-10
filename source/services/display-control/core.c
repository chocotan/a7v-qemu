/* SPDX-License-Identifier: GPL-2.0-only */
#include "core.h"

const struct dc_failed_contract dc_failed_contracts[DC_FAILED_COUNT]={
    {0x14bu,176u},{0x16au,10u},{0x16bu,12u},{0x16cu,12u},{0x15fu,10u},
    {0x11fu,16u},{0x120u,14u},{0x164u,10u},{0x11eu,50u},{0x159u,10u},
    {0x111u,36u},{0x15eu,14u},{0x161u,36u},{0x404u,12u},{0x409u,12u},
    {0x401u,10u},{0x402u,10u},{0x400u,10u},{0x408u,10u},{0x405u,14u},
    {0x406u,10u},{0x40au,10u},{0x41eu,10u},{0x131u,16u},{0x15au,12u},
    {0x128u,20u},{0x169u,12u},{0x135u,24u}
};

static unsigned get16(const unsigned char *p) { return p[0] | (unsigned)p[1]<<8; }
static dc_u32 get32(const unsigned char *p)
{ return (dc_u32)p[0] | (dc_u32)p[1]<<8 | (dc_u32)p[2]<<16 | (dc_u32)p[3]<<24; }
static void put16(unsigned char *p,unsigned v) { p[0]=(unsigned char)v; p[1]=(unsigned char)(v>>8); }
static int zeros(const unsigned char *p,unsigned n)
{ unsigned i; for (i=0;i<n;i++) if (p[i]) return 0; return 1; }
int dc_parameters_valid(int ui_only,const char *profile)
{ return ui_only==1 && profile && !strcmp(profile,DC_PROFILE); }
int dc_endpoint_supported(dc_u32 qid) { return qid==DC_QID; }
int dc_source_valid(dc_u32 source) { return (source&0xfffff000u)==0x81cf6000u; }
static int actor_valid(const struct dc_actor *a)
{ return a && a->is_im==1 && a->tgid && a->start_time && a->start_boottime && a->leader_cookie && a->mm_cookie; }
int dc_actor_equal(const struct dc_actor *a,const struct dc_actor *b)
{
    return actor_valid(a) && actor_valid(b) && a->tgid==b->tgid &&
        a->start_time==b->start_time && a->start_boottime==b->start_boottime &&
        a->exec_id==b->exec_id && a->leader_cookie==b->leader_cookie && a->mm_cookie==b->mm_cookie;
}
int dc_initialize(struct dc_state *s,dc_u64 generation)
{
    if (!s || s->initialized || !generation) return DC_BAD;
    memset(s,0,sizeof(*s)); s->generation=generation; s->initialized=1; return 0;
}
static int device_geometry_valid(unsigned width,unsigned height,unsigned aspect)
{
    if (width>65535 || height>65535 || aspect>3) return 0;
    if (!aspect) return !width && !height;
    if (!width || !height) return 0;
    return aspect==1 ? (dc_u64)width*3==(dc_u64)height*4 :
           aspect==2 ? (dc_u64)width*9==(dc_u64)height*16 :
                       (dc_u64)width*2==(dc_u64)height*3;
}
static int value_equal(const struct dc_value *a,const struct dc_value *b)
{
    return a->known==b->known && a->bytes==b->bytes && a->revision==b->revision &&
        a->scalar==b->scalar && !memcmp(a->payload,b->payload,sizeof(a->payload));
}
int dc_device_info_configure(struct dc_state *s,dc_u64 generation,const struct dc_device_info *info)
{
    struct dc_device_info input; struct dc_value value={0};
    if (!s || !info || !s->initialized || !generation || generation!=s->generation ||
        s->requests || s->commits || s->owner_bound || s->main_source || s->pending || s->uncertain) return DC_BAD;
    memcpy(&input,info,sizeof(input));
    if (!device_geometry_valid(input.panel_width,input.panel_height,input.panel_aspect) ||
        !device_geometry_valid(input.evf_width,input.evf_height,input.evf_aspect)) return DC_BAD;
    value.known=1; value.bytes=10; value.revision=1;
    put16(value.payload,input.panel_width); put16(value.payload+2,input.panel_height);
    put16(value.payload+4,input.evf_width); put16(value.payload+6,input.evf_height);
    value.payload[8]=(unsigned char)input.panel_aspect; value.payload[9]=(unsigned char)input.evf_aspect;
    if (s->values[DC_DEVICE_INFO_0165].known)
        return value_equal(&s->values[DC_DEVICE_INFO_0165],&value) ? 0 : DC_BAD;
    s->values[DC_DEVICE_INFO_0165]=value; return 0;
}
static int device_info_valid(const struct dc_value *value)
{
    const unsigned char *p=value->payload;
    return value->known==1 && value->bytes==10 && value->revision==1 && !value->scalar &&
        zeros(p+10,sizeof(value->payload)-10) &&
        device_geometry_valid(get16(p),get16(p+2),p[8]) &&
        device_geometry_valid(get16(p+4),get16(p+6),p[9]);
}
int dc_readback(const struct dc_state *s,unsigned slot,struct dc_value *value)
{
    if (!s || !s->initialized || !value || slot>=DC_SLOTS) return DC_BAD;
    if (!s->values[slot].known) return DC_BUSY;
    *value=s->values[slot]; return 0;
}
/* Fixed0144 conversion: unknown enum names and trailing u32 stay opaque. */
static void layout_convert_record(unsigned char *dst,const unsigned char *src)
{
    unsigned offset;
    memset(dst,0,DC_LAYOUT_STRIDE); dst[0]=src[0]&0xef;
    dst[1]=src[1]; dst[3]=src[3]; dst[20]=src[20]; dst[21]=src[21]; dst[24]=src[24];
    for (offset=4;offset<20;offset+=2) put16(dst+offset,get16(src+offset));
    memcpy(dst+28,src+28,4);
}
static int layout_lower_validate(const unsigned char *data)
{
    unsigned row,first;
    for (row=0;row<DC_LAYOUT_RECORDS;row++) {
        const unsigned char *p=data+row*DC_LAYOUT_STRIDE;
        if (!p[0]) continue;
        if (!p[1]) for (first=4;first<=12;first+=8) {
            unsigned selector=p[first==4 ? 22 : 23];
            dc_u32 width=selector==1 ? 1920 : selector==2 ? 2048 : 640;
            dc_u32 height=selector==1 || selector==2 ? 1080 : 480;
            if ((dc_u32)get16(p+first)+get16(p+first+4)>width ||
                (dc_u32)get16(p+first+2)+get16(p+first+6)>height) return DC_BAD;
        }
        if (p[1]>=2 || p[24]>=4 || (p[3]>=8 && p[3]!=0x16)) return DC_BAD;
    }
    return 0;
}
static int layout_readback(const unsigned char *bank,const unsigned char *request)
{
    unsigned row,offset;
    for (row=0;row<DC_LAYOUT_RECORDS;row++) {
        const unsigned char *src=request+8+row*DC_LAYOUT_STRIDE;
        const unsigned char *dst=bank+row*DC_LAYOUT_STRIDE;
        unsigned char expected[DC_LAYOUT_STRIDE];
        layout_convert_record(expected,src);
        if (memcmp(dst,expected,sizeof(expected)) || dst[0]!=(src[0]&0xef) ||
            dst[1]!=src[1] || dst[3]!=src[3] || dst[20]!=src[20] || dst[21]!=src[21] ||
            dst[24]!=src[24] || get32(dst+28)!=get32(src+28) ||
            dst[2] || dst[22] || dst[23] || !zeros(dst+25,3)) return DC_BAD;
        for (offset=4;offset<20;offset+=2)
            if (get16(dst+offset)!=get16(src+offset)) return DC_BAD;
    }
    return layout_lower_validate(bank);
}
/* Save only the inactive bank and metadata; the active resource is never scratch. */
struct layout_undo {
    unsigned char bank[DC_LAYOUT_BYTES];
    unsigned active, known, bytes, records, dirty_pending, last_input_bytes, converted_bytes;
    dc_u64 generation, revision;
};
static void layout_save(const struct dc_layout_options *p,struct layout_undo *old,unsigned target)
{
    memcpy(old->bank,p->bank[target],DC_LAYOUT_BYTES);
    old->active=p->active; old->known=p->known; old->bytes=p->bytes; old->records=p->records;
    old->dirty_pending=p->dirty_pending; old->last_input_bytes=p->last_input_bytes;
    old->converted_bytes=p->converted_bytes; old->generation=p->generation; old->revision=p->revision;
}
static void layout_restore(struct dc_layout_options *p,const struct layout_undo *old,unsigned target)
{
    memcpy(p->bank[target],old->bank,DC_LAYOUT_BYTES);
    p->active=old->active; p->known=old->known; p->bytes=old->bytes; p->records=old->records;
    p->dirty_pending=old->dirty_pending; p->last_input_bytes=old->last_input_bytes;
    p->converted_bytes=old->converted_bytes; p->generation=old->generation; p->revision=old->revision;
}
static int layout_metadata_valid(const struct dc_layout_options *p,dc_u64 generation)
{
    if (!p->known) return !p->active && !p->bytes && !p->records && !p->dirty_pending &&
        !p->last_input_bytes && !p->converted_bytes && !p->generation && !p->revision;
    return p->known==1 && p->active<2 && p->bytes==DC_LAYOUT_BYTES && p->records==DC_LAYOUT_RECORDS &&
        p->dirty_pending==1 && p->last_input_bytes==DC_MAX_REQUEST && p->converted_bytes==DC_LAYOUT_BYTES &&
        p->generation==generation && p->revision;
}
static int parse(const unsigned char *p,unsigned n,unsigned *slot,int *reply,int *main_source)
{
    unsigned c,i;
    static const unsigned char reverse[6][3]={{0,0,0},{0,1,1},{1,1,0},{0,1,0},{1,0,1},{0,0,1}};
    if (n<8 || get16(p)!=0x200d || get16(p+4)!=n || get16(p+6)!=0x8001) return DC_BAD;
    c=get16(p+2); *reply=0; *main_source=0;
    switch (c) {
    case 0x118:
        if (n!=22 || p[8]!=3 || p[9]>1 || p[10]>1 || !zeros(p+11,6) ||
            p[17]>2 || p[18] || p[19]>1 || p[20]>2 || p[21]>1) return DC_BAD;
        *slot=DC_PANEL; *main_source=1; break;
    case 0x119:
        if (n!=28 || !zeros(p+11,17)) return DC_BAD;
        for (i=0;i<6;i++) if (!memcmp(p+8,reverse[i],3)) break;
        if (i==6) return DC_BAD;
        *slot=DC_REVERSE; *reply=1; break;
    case 0x11a:
        /* LCD and LCD-dim share this wire; EVF device2/auto remains unadmitted. */
        if (n!=14 || p[8]!=1 || p[9]!=14 || p[10] || p[11]!=14 || p[13] ||
            !(p[12]==2 || p[12]==4 || p[12]==6 || p[12]==8 || p[12]==10 || p[12]==14)) return DC_BAD;
        *slot=DC_LCD; *reply=1; break;
    case 0x15c:
        if (n!=10 || p[8]>5 || p[9]) return DC_BAD;
        *slot=DC_LUT; *reply=1; break;
    case 0x160:
        if (n!=10 || p[8]!=2 || p[9]) return DC_BAD;
        *slot=DC_BOOT_SETTING; *reply=1; break;
    case 0x13f: case 0x155: case 0x15b:
        if (n!=10 || p[8]>1 || p[9]) return DC_BAD;
        *slot=c==0x13f ? DC_OSD_13F : c==0x155 ? DC_OSD_155 : DC_OSD_15B;
        *main_source=1; break;
    case 0x142:
        if (n!=24 || !zeros(p+8,3) || p[11]!=1 || p[12]!=1 || !zeros(p+13,3) ||
            !dc_source_valid(get32(p+16)) || !zeros(p+20,4)) return DC_BAD;
        *slot=DC_NOTIFY_142; break;
    case 0x11b:
        if (n!=10 || p[8]!=3 || p[9]<1 || p[9]>16) return DC_BAD;
        *slot=DC_FONT; break;
    case 0x422: case 0x302:
        /* Original cold constructors supply1; other policies are not admitted here. */
        if (n!=10 || p[8]!=1 || p[9]) return DC_BAD;
        *slot=c==0x422 ? DC_TC_STEPPING_0422 : DC_TC_0302; break;
    case 0x421: case 0x41f:
        /* Source CP stores an opaque u8 as u32; no physical policy/apply is claimed. */
        if (n!=10 || p[9]) return DC_BAD;
        *slot=c==0x421 ? DC_TC_0421 : DC_TC_041F; break;
    case 0x165:
        if (n!=8) return DC_BAD;
        *slot=DC_DEVICE_INFO_0165; *reply=1; break;
    case 0x162:
        if (n!=10 || p[8]>1 || p[9]>1) return DC_BAD;
        *slot=DC_OSD_0162; *reply=1; break;
    case 0x154:
        /* shortcut: only observed mask7 is admitted; other masks need their own source contract. */
        if (n!=10 || p[8]!=7 || p[9]) return DC_BAD;
        *slot=DC_OSD_ONOFF_0154; break;
    case 0x13a:
        /* Original3a7434c copies the full slope byte and maps device0/1/other to2/1/0. */
        if (n!=10 || p[9]>2) return DC_BAD;
        *slot=DC_PANEL_BRIGHTNESS_SLOPE_013A; *reply=1; break;
    case 0x148: {
        static const unsigned char accepted[32]={
            7,1,1,0, 0,0,0,0, 0x80,2,0xe0,1, 0,0,0,0,
            0,0,0,0, 0,0,0,0, 3,0,0,0, 0,0,0,0
        };
        /* shortcut: exact retained configuration acceptance; physical apply/fanout remains unverified. */
        if (n!=40 || memcmp(p+8,accepted,sizeof(accepted))) return DC_BAD;
        *slot=DC_YUV_LAYOUT_0148; *reply=1; break;
    }
    case 0x500:
        if (n!=10 || p[8]!=1 || p[9]) return DC_BAD;
        *slot=DC_ASYNC_GATE_0500; *reply=1; *main_source=1; break;
    case 0x144:
        if (n!=DC_MAX_REQUEST) return DC_BAD;
        *slot=DC_LAYOUT_OPTIONS_0144; *reply=1; break;
    case 0x143:
        /* appFw 3a7451c normalizes input==1 to one byte and clears the other byte. */
        if (n!=10 || p[8]>1 || p[9]) return DC_BAD;
        *slot=DC_CONTROL_0143; *reply=1; break;
    case 0x301:
        /* shortcut: only the native zero path/mode/format tuple; other policies require a source-bound contract. */
        if (n!=12 || !zeros(p+8,4)) return DC_BAD;
        *slot=DC_ADF_PATH_0301; *reply=1; break;
    case 0x170: case 0x110:
        /* Original handlers zero-extend the byte into independent ownedu32 controls. */
        if (n!=10 || p[8]>1 || p[9]) return DC_BAD;
        *slot=c==0x170 ? DC_CONTROL_0170 : DC_CONTROL_0110; *reply=1; break;
    case 0x145:
        /* shortcut: source-proven modes0/1 only; other source modes need a separate virtual contract. */
        if (n!=10 || get16(p+8)>1) return DC_BAD;
        *slot=DC_MODE_0145; *reply=1; break;
    case 0x41d:
        /* Originalb112496/a4 zero-extends payload byte to ownedu32; completion141d is12B. */
        if (n!=10 || p[9]) return DC_BAD;
        *slot=DC_CONTROL_041D; *reply=1; break;
    case 0x172:
        /* appFw 3a7c848 maps mode0/1/2 to little-endian0/1/0101; no finder pixels claimed. */
        if (n!=10 || (get16(p+8)!=0 && get16(p+8)!=1 && get16(p+8)!=0x101)) return DC_BAD;
        *slot=DC_FINDER_HDR_0172; *reply=1; break;
    case 0x13e:
        if (n!=8) return DC_BAD;
        *slot=DC_YUV_READ_013E; *reply=1; break;
    case 0x15d:
        /* shortcut: original observed mode0 only; other bytes need separate policy evidence. */
        if (n!=10 || p[8] || p[9]) return DC_BAD;
        *slot=DC_CONTROL_015D; *reply=1; break;
    case 0x14e: {
        static const unsigned char accepted[8]={3,0,1,0,0,0xeb,0x80,0x80};
        /* shortcut: observed mask/mode/color tuple only; other plane policies need their own contract. */
        if (n!=16 || memcmp(p+8,accepted,8)) return DC_BAD;
        *slot=DC_COLOR_014E; *reply=1; break;
    }
    case 0x14c:
        /* shortcut: only the retained 20B record with scalar 2 and a zero tail was observed;
         * other values need their own source contract. */
        if (n!=20 || p[8]!=2 || !zeros(p+9,11)) return DC_BAD;
        *slot=DC_OSD_014C; *reply=1; break;
    default:
        for (i=0;i<DC_FAILED_COUNT;i++) if (c==dc_failed_contracts[i].command) {
            if (n!=dc_failed_contracts[i].request_bytes) return DC_BAD;
            *slot=DC_FAILED_FIRST+i;*reply=1;return 0;
        }
        return DC_BAD;
    }
    return 0;
}
static int queue_empty(const struct dc_ops *o,void *ctx,dc_u32 qid,int main_waiter)
{
    struct dc_queue q={0}; int rc=o->queue(ctx,qid,&q);
    /* Original0500 main receiver blocks in rcv_msg_tmo; word1 also counts this waiter. */
    if (!rc && (q.queued || q.async_callbacks>(main_waiter ? 1u : 0u) || q.broadcast || q.sync_callback)) rc=DC_BUSY;
    return rc;
}
static int reject(struct dc_state *s,struct dc_record *r,int rc)
{
    r->error=rc; s->rejected++; s->last=*r;
    if (!s->first_failure.sequence) s->first_failure=*r;
    return rc;
}
int dc_dispatch(struct dc_state *s,const struct dc_actor *actor,int transport_sync,
                dc_u32 qid,dc_u32 source,void *body,int bytes,const struct dc_ops *o,void *ctx)
{
    struct dc_record r={0}; struct dc_value before,after,observed;
    struct layout_undo layout_before;
    struct dc_async_gate gate_before;
    struct dc_field_tx field_tx={0};
    unsigned slot=0,target=0,layout_prepared=0;
    int needs_reply=0,main=0,rc; void *reply=NULL;
    dc_u32 new_main=0;
    unsigned char completion[18]={0};
    if (!s || !s->initialized || !s->generation || !o || !o->queue || !o->allocate || !o->source ||
        !o->send || !o->release || !o->interrupted) return DC_BAD;
    if (!dc_endpoint_supported(qid)) { s->outside++; return DC_BAD; }
    /* Same-task direct core reentry must not overwrite the outer transaction ledger. */
    if (s->pending) return DC_BUSY;
    if (s->requests==~(dc_u64)0) return DC_UNCERTAIN;
    r.sequence=++s->requests; r.generation=s->generation; r.qid=qid; r.source=source;
    r.request=(dc_u64)(unsigned long)body; r.bytes=bytes; r.transport_sync=transport_sync;
    r.request_owner=body ? DC_CALLER : DC_NONE;
    r.allocate_rc=r.send_rc=r.request_free_rc=r.reply_free_rc=DC_NOT_CALLED;
    r.value_readback_rc=DC_NOT_CALLED; r.value_slot=DC_SLOTS;
    if (body && bytes>0) {
        r.raw_bytes=(unsigned)bytes<sizeof(r.raw) ? (unsigned)bytes : sizeof(r.raw);
        memcpy(r.raw,body,r.raw_bytes);
        if (bytes>=4) r.command=get16(r.raw+2);
    }
    if (s->uncertain) return reject(s,&r,DC_UNCERTAIN);
    if (transport_sync || !body || bytes<8 || bytes>(int)DC_MAX_REQUEST || !actor_valid(actor) ||
        (s->owner_bound && !dc_actor_equal(&s->owner,actor))) return reject(s,&r,DC_BAD);
    rc=parse(r.raw,(unsigned)bytes,&slot,&needs_reply,&main);
    if (rc || (!dc_source_valid(source) &&
        !(slot==DC_YUV_READ_013E && (source&0xfffff000u)==0x80946000u))) return reject(s,&r,rc ? rc:DC_BAD);
    r.value_slot=slot;
    if (main) new_main=source;
    if (slot==DC_NOTIFY_142) new_main=get32(r.raw+16);
    if (new_main && s->main_source && new_main!=s->main_source) return reject(s,&r,DC_BAD);
    if (slot==DC_ASYNC_GATE_0500 && !s->main_source) return reject(s,&r,DC_BUSY);
    if (s->commits==~(dc_u64)0) return reject(s,&r,DC_UNCERTAIN);
    if (slot==DC_LAYOUT_OPTIONS_0144 && !layout_metadata_valid(&s->layout_options,s->generation))
        return reject(s,&r,DC_BUSY);
    if (slot==DC_PANEL_BRIGHTNESS_SLOPE_013A || slot==DC_YUV_LAYOUT_0148 || slot==DC_LAYOUT_OPTIONS_0144 ||
        slot==DC_OSD_0162 || slot==DC_OSD_014C || slot==DC_FINDER_HDR_0172 || slot==DC_CONTROL_0143 || slot==DC_MODE_0145 ||
        slot==DC_ADF_PATH_0301 || slot==DC_CONTROL_0170 || slot==DC_CONTROL_0110 || slot==DC_COLOR_014E || slot==DC_CONTROL_015D || slot==DC_YUV_READ_013E || slot>=DC_FAILED_FIRST) {
        struct dc_value info;
        rc=dc_readback(s,DC_DEVICE_INFO_0165,&info);
        if (!rc && (!device_info_valid(&info) || !info.payload[8])) rc=DC_BUSY;
        if (!rc && (slot==DC_YUV_LAYOUT_0148 || slot==DC_LAYOUT_OPTIONS_0144 || slot==DC_OSD_0162 ||
                    slot==DC_OSD_014C || slot==DC_FINDER_HDR_0172 || slot==DC_CONTROL_0143 || slot==DC_MODE_0145 ||
                    slot==DC_ADF_PATH_0301 || slot==DC_CONTROL_0170 || slot==DC_CONTROL_0110 || slot==DC_COLOR_014E || slot==DC_CONTROL_015D || slot==DC_YUV_READ_013E || slot>=DC_FAILED_FIRST)) {
            const unsigned char *p=info.payload;
            unsigned width=get16(p),height=get16(p+2);
            if (width!=640 || height!=480 || p[8]!=1 || get16(p+4) || get16(p+6) || p[9]) rc=DC_BUSY;
            if (!rc && slot==DC_YUV_LAYOUT_0148 &&
                (get16(r.raw+12)+get16(r.raw+16)>width || get16(r.raw+14)+get16(r.raw+18)>height)) rc=DC_BUSY;
        }
        if (rc) { r.value_readback_rc=rc; return reject(s,&r,rc); }
    }
    before=s->values[slot]; after=before;
    if (slot==DC_DEVICE_INFO_0165) {
        rc=dc_readback(s,slot,&after);
        if (!rc && !device_info_valid(&after)) rc=DC_BUSY;
        if (rc) { r.value_readback_rc=rc; return reject(s,&r,rc); }
    } else {
        after.known=1; after.bytes=slot==DC_LAYOUT_OPTIONS_0144 || (slot>=DC_FAILED_FIRST && !dc_fields_owned(r.command)) ? 0 : (unsigned)bytes-8;
        after.revision=s->commits+1;
        memset(after.payload,0,sizeof(after.payload)); memcpy(after.payload,r.raw+8,after.bytes);
        after.scalar=slot==DC_YUV_READ_013E || (slot>=DC_FAILED_FIRST && !dc_fields_owned(r.command)) ? (dc_u32)~0u : slot==DC_PANEL ? (dc_u32)r.raw[9] :
                     slot==DC_OSD_ONOFF_0154 ? (dc_u32)(r.raw[8]&0xef) :
                     slot==DC_PANEL_BRIGHTNESS_SLOPE_013A || slot==DC_ASYNC_GATE_0500 || slot==DC_CONTROL_041D || slot==DC_MODE_0145 || slot==DC_CONTROL_0170 || slot==DC_CONTROL_0110 ? (dc_u32)r.raw[8] :
                     slot>=DC_TC_STEPPING_0422 && slot<=DC_TC_041F ? (dc_u32)r.raw[8] : 0;
    }
    s->pending=1;
    if (slot>=DC_FAILED_FIRST) {
        memcpy(s->failed_request,body,(unsigned)bytes);s->failed_request_bytes=(unsigned)bytes;
    }
    gate_before=s->async_gate;
    if (slot>=DC_FAILED_FIRST && dc_fields_owned(r.command)) {
        rc=dc_fields_stage(&s->fields,r.command,body,(unsigned)bytes,&field_tx);
        if (!rc)rc=dc_fields_commit(&s->fields,&field_tx);
        if (rc) { r.value_readback_rc=rc;goto rollback; }
    }
    if (slot==DC_ASYNC_GATE_0500) {
        s->async_gate.known=1; s->async_gate.gate=(dc_u32)r.raw[8]; s->async_gate.saved_source=source;
        s->async_gate.generation=s->generation; s->async_gate.revision=after.revision;
    }
    if (slot==DC_LAYOUT_OPTIONS_0144) {
        struct dc_layout_options *p=&s->layout_options; unsigned row;
        target=p->known ? p->active^1u : 0;
        layout_save(p,&layout_before,target); layout_prepared=1;
        for (row=0;row<DC_LAYOUT_RECORDS;row++)
            layout_convert_record(p->bank[target]+row*DC_LAYOUT_STRIDE,
                                  (const unsigned char *)body+8+row*DC_LAYOUT_STRIDE);
        rc=layout_readback(p->bank[target],body);
        if (rc) { r.value_readback_rc=rc; goto rollback; }
        p->active=target; p->known=1; p->bytes=DC_LAYOUT_BYTES; p->records=DC_LAYOUT_RECORDS;
        p->dirty_pending=1; p->last_input_bytes=(unsigned)bytes; p->converted_bytes=DC_LAYOUT_BYTES;
        p->generation=s->generation; p->revision=after.revision;
        /* Bounded result/shape summary; it never substitutes for the owned768B readback. */
        after.bytes=8; put16(after.payload,DC_LAYOUT_BYTES); put16(after.payload+2,DC_LAYOUT_RECORDS);
        after.payload[4]=(unsigned char)target; after.payload[5]=1;
    }
    /* Prepare owned writes; queries only read the configured source, never its request tail. */
    if (slot!=DC_DEVICE_INFO_0165) s->values[slot]=after;
    rc=dc_readback(s,slot,&observed);
    if (!rc && !value_equal(&after,&observed)) rc=DC_BAD;
    if (!rc && slot==DC_ASYNC_GATE_0500 &&
        (s->async_gate.known!=1 || s->async_gate.gate!=1 || s->async_gate.saved_source!=source ||
         s->async_gate.generation!=s->generation || s->async_gate.revision!=after.revision)) rc=DC_BAD;
    r.value_readback_rc=rc;
    if (!rc) r.value_scalar=observed.scalar;
    if (!rc && o->interrupted(ctx)) rc=DC_BUSY;
    if (rc) goto rollback;
    if (needs_reply) {
        rc=queue_empty(o,ctx,source,slot==DC_YUV_READ_013E || (slot==DC_ASYNC_GATE_0500 && source==s->main_source));
        if (rc) goto rollback;
        r.reply_bytes=slot==DC_DEVICE_INFO_0165 ? 18 : 12;
        r.allocate_rc=o->allocate(ctx,source,&reply,r.reply_bytes);
        r.reply=(dc_u64)(unsigned long)reply;
        if (reply==body) { r.reply_owner=DC_UNRESOLVED; s->uncertain=1; rc=DC_UNCERTAIN; goto rollback; }
        if (reply) r.reply_owner=DC_PROVIDER;
        rc=r.allocate_rc; if (!rc && !reply) rc=DC_BAD;
        if (rc) goto discard;
        put16(completion,0x200d); put16(completion+2,r.command|0x1000);
        put16(completion+4,r.reply_bytes); put16(completion+6,0x8001);
        if (slot==DC_DEVICE_INFO_0165) memcpy(completion+8,observed.payload,10);
        if (slot==DC_YUV_READ_013E || slot>=DC_FAILED_FIRST) { put16(completion+8,observed.scalar);put16(completion+10,observed.scalar>>16); }
        memcpy(reply,completion,r.reply_bytes); o->source(ctx,reply,qid);
        rc=queue_empty(o,ctx,source,slot==DC_YUV_READ_013E || (slot==DC_ASYNC_GATE_0500 && source==s->main_source));
        if (rc) goto discard;
        if (o->interrupted(ctx)) { rc=DC_BUSY; goto discard; }
        /* Original body stays caller-owned until send: recheck full0144 data and metadata. */
        if (slot==DC_LAYOUT_OPTIONS_0144 &&
            (memcmp(body,r.raw,r.raw_bytes) || !layout_metadata_valid(&s->layout_options,r.generation) ||
             s->generation!=r.generation || s->layout_options.active!=target ||
             s->layout_options.revision!=after.revision ||
             layout_readback(s->layout_options.bank[target],body))) { rc=DC_BAD; goto discard; }
        if (slot==DC_ASYNC_GATE_0500 &&
            (s->async_gate.known!=1 || s->async_gate.gate!=1 || s->async_gate.saved_source!=source ||
             s->async_gate.generation!=r.generation || s->async_gate.revision!=after.revision ||
             s->main_source!=source || s->generation!=r.generation)) { rc=DC_BAD; goto discard; }
        if (slot>=DC_FAILED_FIRST && (s->failed_request_bytes!=(unsigned)bytes ||
            memcmp(body,r.raw,r.raw_bytes) || memcmp(body,s->failed_request,(unsigned)bytes))) {
            rc=DC_BAD;goto discard;
        }
        if (field_tx.prepared && dc_fields_verify(&s->fields,&field_tx)) { rc=DC_BAD;goto discard; }
        r.send_rc=o->send(ctx,source,reply); rc=r.send_rc;
        if (rc) goto discard;
        r.published=1; r.reply_owner=DC_RECEIVER; s->replies++;
        /* A published native completion is irreversible even if the later request free fails. */
        r.request_owner=DC_PROVIDER;
    }
    r.request_free_rc=o->release(ctx,qid,body); rc=r.request_free_rc;
    if (rc) { r.request_owner=DC_UNRESOLVED; s->uncertain=1; if (!r.published) goto rollback; }
    else { r.request_owner=DC_FREED; s->request_frees++; }
    if (!r.published && o->interrupted(ctx)) { s->uncertain=1; rc=DC_UNCERTAIN; goto rollback; }
    if (!s->owner_bound) { s->owner=*actor; s->owner_bound=1; }
    if (new_main) s->main_source=new_main;
    if (field_tx.prepared && dc_fields_finish(&s->fields,&field_tx,0)) { s->uncertain=1;rc=DC_UNCERTAIN; }
    s->commits++; r.committed=1;
    if (rc || (r.published && o->interrupted(ctx))) { s->uncertain=1; if (!rc) rc=DC_UNCERTAIN; }
    s->pending=0;
    if (rc) return reject(s,&r,rc);
    s->last=r; return 0;
discard:
    if (reply) {
        r.reply_free_rc=o->release(ctx,source,reply);
        if (!r.reply_free_rc) { r.reply_owner=DC_FREED; s->reply_frees++; }
        else { r.reply_owner=DC_UNRESOLVED; s->uncertain=1; rc=r.reply_free_rc; }
    }
rollback:
    if (field_tx.prepared && dc_fields_finish(&s->fields,&field_tx,1)) { s->uncertain=1;rc=DC_UNCERTAIN; }
    if (layout_prepared) layout_restore(&s->layout_options,&layout_before,target);
    if (slot==DC_ASYNC_GATE_0500) s->async_gate=gate_before;
    if (slot!=DC_DEVICE_INFO_0165) s->values[slot]=before;
    r.rollback=1; s->pending=0;
    return reject(s,&r,rc);
}
