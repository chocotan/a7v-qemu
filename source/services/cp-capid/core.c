/* SPDX-License-Identifier: GPL-2.0-only */
#include "core.h"

static cp_u32 get32(const void *p) { cp_u32 v; memcpy(&v,p,4); return v; }
static cp_u64 get64(const void *p) { cp_u64 v; memcpy(&v,p,8); return v; }
static void put32(void *p,cp_u32 v) { memcpy(p,&v,4); }
static void put64(void *p,cp_u64 v) { memcpy(p,&v,8); }
static const cp_u32 initial[5]={1024,0,0,0,0};
static const cp_u32 empty[5]={1024,1023,1023,1023,0};

int cp_parameters_valid(int ui_only,const char *model,cp_u64 offset)
{
    return ui_only==1 && model && !strcmp(model,CP_MODEL) && offset<=CP_SPAN-CP_TABLE_BYTES && !(offset&4095);
}
static int actor_valid(const struct cp_actor *a)
{
    return a && a->is_im==1 && a->tgid && a->leader_cookie && a->mm_cookie && a->start_time && a->start_boottime;
}
int cp_actor_equal(const struct cp_actor *a,const struct cp_actor *b)
{
    return actor_valid(a) && actor_valid(b) && a->tgid==b->tgid &&
        a->start_time==b->start_time && a->start_boottime==b->start_boottime &&
        a->self_exec_id==b->self_exec_id && a->leader_cookie==b->leader_cookie && a->mm_cookie==b->mm_cookie;
}
static int ops_valid(const struct cp_ops *o)
{
    return o && o->read && o->write && o->publish && o->queue && o->allocate && o->source && o->send && o->release && o->interrupted;
}
static int read_twice(const struct cp_ops *o,void *c,unsigned char out[20])
{
    unsigned char again[20]; int rc=o->read(c,0,out,20);
    if (!rc) rc=o->read(c,0,again,20);
    if (!rc && memcmp(out,again,20)) rc=CP_BAD;
    return rc;
}
int cp_initialize(struct cp_state *s,const struct cp_resource *lease,cp_u64 offset,
                  const struct cp_ops *o,void *c)
{
    unsigned char zeros[256]={0},readback[256],header[20];
    cp_u64 at; int rc;
    if (!s || s->phase!=CP_UNBOUND || !lease || !ops_valid(o) ||
        !cp_parameters_valid(1,CP_MODEL,offset) || !lease->generation || lease->bytes!=CP_TABLE_BYTES ||
        lease->logical!=CP_LOGICAL+offset || lease->physical!=CP_PHYSICAL+offset) return CP_BAD;
    for (at=0;at<CP_TABLE_BYTES;at+=sizeof(zeros)) {
        size_t bytes=CP_TABLE_BYTES-at<sizeof(zeros) ? (size_t)(CP_TABLE_BYTES-at) : sizeof(zeros);
        rc=o->write(c,at,zeros,bytes); if (rc) return rc;
    }
    rc=o->write(c,0,initial,sizeof(initial)); if (rc) return rc;
    rc=read_twice(o,c,header); if (rc) return rc;
    if (memcmp(header,initial,20)) return CP_BAD;
    for (at=20;at<CP_TABLE_BYTES;at+=sizeof(zeros)) {
        size_t bytes=CP_TABLE_BYTES-at<sizeof(zeros) ? (size_t)(CP_TABLE_BYTES-at) : sizeof(zeros);
        rc=o->read(c,at,readback,bytes); if (rc) return rc;
        if (memcmp(readback,zeros,bytes)) return CP_BAD;
    }
    s->lease=*lease; s->phase=CP_BOUND;
    return 0;
}
/* A registered async callback is the AP-side receive binding, not a waiting message: only a
 * queued message (or broadcast/sync shape) collides with a new reply. CAP keeps the stricter
 * all-zero requirement from its own earlier evidence. */
static int queue_ready(const struct cp_ops *o,void *c,cp_u32 qid,struct cp_record *r,unsigned strict)
{
    memset(&r->queue,0,sizeof(r->queue));
    r->queue_rc=o->queue(c,qid,&r->queue);
    if (!r->queue_rc && (r->queue.queued || r->queue.broadcast || r->queue.sync_callback ||
        (strict==1 && r->queue.async_callbacks) || (strict==2 && r->queue.async_callbacks>1)))
        r->queue_rc=CP_BUSY;
    return r->queue_rc;
}
void cp_record_start(struct cp_state *s,struct cp_record *r,const struct cp_actor *actor,
                         int sync,cp_u32 qid,cp_u32 source,void *body,int size)
{
    memset(r,0,sizeof(*r));
    if (s->requests!=(cp_u64)-1) s->requests++;
    r->sequence=s->requests;
    if (actor) r->actor=*actor;
    r->qid=qid; r->source=source; r->size=size; r->synchronous=sync;
    r->request_pointer=(cp_u64)(unsigned long)body;
    r->request_owner=body ? CP_OWNER_CALLER : CP_OWNER_NONE;
    r->queue_rc=r->allocate_rc=r->send_rc=r->request_free_rc=r->reply_free_rc=CP_NOT_CALLED;
    r->rollback_rc=r->publish_rc=r->setter_rc=r->readback_rc=CP_NOT_CALLED;
    r->cec_metadata_rc=r->cec_interrupt_rc=CP_NOT_CALLED;
    r->release_metadata_rc=r->release_interrupt_rc=r->release_inventory_rc=r->release_queue_native_rc=CP_NOT_CALLED;
    r->raw_bytes=body && qid==CP_IMAGING_QID && size>0 && size<=40 ?
        (unsigned)size : body ? cp_record_prefix_bytes(qid,size,body) : 0;
    if (r->raw_bytes) memcpy(r->raw,body,r->raw_bytes);
    if ((qid==CP_IMAGING_QID || qid==CP_CEC_QID || qid==CP_RELEASE_QID) && r->raw_bytes>=4)
        r->command=(unsigned)r->raw[2]|((unsigned)r->raw[3]<<8);
    else if (r->raw_bytes>=8) r->command=get32(r->raw+4);
}
int cp_record_fail(struct cp_state *s,struct cp_record *r,int rc)
{
    if (!rc) rc=CP_BAD;
    r->error=rc;
    if (s->rejected!=(cp_u64)-1) s->rejected++;
    if (s->failures!=(cp_u64)-1) s->failures++;
    if (r->request_owner==CP_OWNER_CALLER && s->caller_retained!=(cp_u64)-1) s->caller_retained++;
    /* First failure owns the retained transaction ledger; later refusals never overwrite it. */
    if (!s->quarantined) s->first_failure=*r;
    s->quarantined=1; s->last=*r;
    return rc;
}
int cp_refuse(struct cp_state *s,const struct cp_actor *a,int synchronous,
              cp_u32 qid,cp_u32 source,void *body,int size,int error)
{
    struct cp_record r;
    if (!s) return CP_BAD;
    cp_record_start(s,&r,a,synchronous,qid,source,body,size);
    return cp_record_fail(s,&r,error);
}
int cp_endpoint_supported(const struct cp_state *s,cp_u32 qid)
{
    return cp_selector_routed(s,qid) || cp_release_routed(s,qid) || cp_display_routed(s,qid) || cp_mp_routed(s,qid) || cp_imaging_routed(s,qid) || cp_cec_routed(s,qid) || qid==CP_QID || qid==CP_SYNC_QID || (s && s->audio.enabled && qid==DA_QID) ||
        (s && s->hdmi.enabled && (qid==CP_HDMI_QID || qid==CP_ADF_QID || qid==CP_LEVEL_QID || qid==CP_ONEWAY_QID)) ||
        /* CP application channel family; answered in cp_app_dispatch. */
        (qid>=0x90580000u && qid<=0x905affffu) || qid==0x91670464u;
}
static int deliver(struct cp_state *s,struct cp_record *r,const void *data,unsigned bytes,
                   enum cp_phase next,int reply_kind,const struct cp_ops *o,void *c,void *body)
{
    void *reply=NULL;
    int rc,free_rc;
    /* 0=owned control, 1=CAP table, 2=failed business result with no ready/state commit. */
    rc=queue_ready(o,c,r->source,r,reply_kind); if (rc) return rc;
    r->reply_bytes=bytes;
    r->allocate_rc=o->allocate(c,r->source,&reply,bytes);
    r->reply_pointer=(cp_u64)(unsigned long)reply;
    if (reply) r->reply_owner=CP_OWNER_PROVIDER;
    rc=r->allocate_rc;
    if (!rc && !reply) rc=CP_BAD;
    if (rc) goto discard;
    if (reply_kind==2 && reply==body) {
        r->reply_owner=CP_OWNER_UNCERTAIN;
        return CP_BAD;
    }
    memcpy(reply,data,bytes); o->source(c,reply,r->qid);
    rc=queue_ready(o,c,r->source,r,reply_kind); if (rc) goto discard;
    if (reply_kind==1 && !s->lease_published) {
        r->publish_rc=o->publish(c);
        rc=r->publish_rc; if (rc) goto discard;
        s->lease_published=1;
    }
    /* A nested known-endpoint refusal before publication must stop the outer send. */
    if (s->quarantined || o->interrupted(c)) { rc=CP_QUARANTINED; goto discard; }
    if (reply_kind==2) {
        cp_u32 actual_source=0;
        int actual_bytes=0;
        rc=o->message_info(c,body,&actual_source,&actual_bytes);
        if (!rc && (actual_source!=r->source || actual_bytes!=r->size || s->unavailable_wire_bytes!=(unsigned)r->size ||
            memcmp(body,s->unavailable_wire,(unsigned)r->size))) rc=CP_BAD;
        if (!rc) rc=o->message_info(c,reply,&actual_source,&actual_bytes);
        if (!rc && (actual_source!=r->qid || actual_bytes!=(int)bytes || memcmp(reply,data,bytes))) rc=CP_BAD;
        if (!rc && (!s->imaging.enabled || s->imaging.owner!=s ||
            s->imaging.generation!=s->lease.generation ||
            s->imaging.instance_generation!=s->instance_generation || s->phase!=CP_ENABLED ||
            !cp_actor_equal(&s->owner,&r->actor) || (r->command<0x4000 ? s->imaging.unavailable_prepares : s->imaging.unavailable_controls)==(cp_u64)-1)) rc=CP_BAD;
        if (rc) goto discard;
    }
    if (reply_kind==0) {
        struct cp_hdmi_values observed;
        r->readback_rc=cp_hdmi_readback(s,&observed); rc=r->readback_rc;
        if (!rc && memcmp(&observed,&r->control_after,sizeof(observed))) rc=r->readback_rc=CP_BAD;
        if (rc) goto discard;
    }
    r->send_rc=o->send(c,r->source,reply);
    rc=r->send_rc; if (rc) goto discard;
    r->published=1; r->reply_owner=CP_OWNER_AP_QUEUE; s->replies++;
    s->phase=next;
    if (reply_kind==0) s->hdmi.commits++;
    /* Enqueued reply is irrevocable, including when request release later fails. */
    r->request_owner=CP_OWNER_PROVIDER;
    r->request_free_rc=o->release(c,r->qid,body); rc=r->request_free_rc;
    if (!rc) { r->request_owner=CP_OWNER_FREED; s->request_frees++; }
    if (!rc && s->quarantined) rc=CP_QUARANTINED;
    return rc;
discard:
    if (reply) {
        free_rc=o->release(c,r->source,reply); r->reply_free_rc=free_rc;
        if (!free_rc) { r->reply_owner=CP_OWNER_FREED; s->reply_frees++; }
        else rc=free_rc;
    }
    return rc;
}
unsigned cp_imaging_unavailable_bytes(cp_u32 command)
{
    switch (command) {
    case 0x3000:case 0x3001:case 0x3003:case 0x3006:case 0x3007:
    case 0x3012:case 0x302c:case 0x3030:return 24;
    case 0x4073:case 0x4173:case 0x4057:case 0x409d:return 12;
    case 0x402d:return 28;
    case 0x4014:case 0x4000:return 24;
    case 0x40c8:return 332;
    default:return 0;
    }
}
int cp_imaging_unavailable(struct cp_state *s,struct cp_record *r,void *body,
                           const struct cp_ops *o,void *c)
{
    unsigned char reply[16]={1,0};
    cp_u32 source=0;
    unsigned reply_bytes;
    int bytes=0,rc;
    if (!s || !r) return CP_BAD;
    if (!body || !ops_valid(o) || !o->message_info || !s->imaging.enabled ||
        s->phase!=CP_ENABLED || !s->lease_published || r->source!=CP_IMAGING_SOURCE ||
        !cp_imaging_unavailable_bytes(r->command) ||
        r->size!=(int)cp_imaging_unavailable_bytes(r->command) || r->raw_bytes<8 ||
        r->raw[0]!=(r->command<0x4000 ? 0 : 5) || r->raw[1] ||
        (r->command<0x4000 ? s->imaging.unavailable_prepares : s->imaging.unavailable_controls)==(cp_u64)-1 || s->replies==(cp_u64)-1 ||
        s->request_frees==(cp_u64)-1) return cp_record_fail(s,r,CP_BAD);
    s->pending=1;
    memcpy(s->unavailable_wire,body,(unsigned)r->size);s->unavailable_wire_bytes=(unsigned)r->size;
    rc=o->message_info(c,body,&source,&bytes);
    if (!rc && (source!=CP_IMAGING_SOURCE || bytes!=r->size || memcmp(body,s->unavailable_wire,(unsigned)r->size) ||
                memcmp(body,r->raw,r->raw_bytes))) rc=CP_BAD;
    if (!rc) rc=o->interrupted(c);
    if (rc) { s->pending=0; return cp_record_fail(s,r,rc); }
    memcpy(reply+2,r->raw+2,6);
    /* Native f001 is failure; no preparation/control pipeline completion is fabricated. */
    put32(reply+8,0xf001);
    /* 3003 expects16B; its extra flags are ignored by the original caller on failure. */
    reply_bytes=r->command==0x3003 ? 16u:12u;
    rc=deliver(s,r,reply,reply_bytes,s->phase,2,o,c,body);
    if (r->published) {
        if (r->command<0x4000) s->imaging.unavailable_prepares++;
        else s->imaging.unavailable_controls++;
        s->imaging.last_unavailable_cookie=get32(r->raw+4);
    }
    s->pending=0;
    if (rc) return cp_record_fail(s,r,rc);
    s->last=*r;
    return 0;
}
static unsigned get16(const void *p) { unsigned short v; memcpy(&v,p,2); return v; }
static void put16(void *p,unsigned v) { unsigned short n=(unsigned short)v; memcpy(p,&n,2); }
/* 0x9059000e is served by the CP application (the constant is in cpapp-b.bin and in the
 * AVBB_SCN_START_VIDEO / STOP_VIDEO / PANELEVF scenario modules), not by a peripheral we
 * model. Its record uses the same 24 byte header as the ADF family with inner tag 0x2001
 * and command 0x0205. Answering it stops the CP_BAD refusal that quarantines every later
 * request; the reply is a protocol acknowledgement, not rendered video and not Sony data. */
#define CP_APP_QID 0x9059000eu
/* get_infra_pin is a generic pin-protocol frame, independent of the destination's business
 * model: 24B inner request, 32B inner reply with the destination pin id appended at inner+24.
 * Return 0 for other frames, CP_BAD for a malformed one, or the reply byte count. */
static int cp_get_pin_reply(struct cp_record *r,void *body,int size,unsigned char *reply)
{
    unsigned char *p=body,*inner=p+24;
    if (size!=48 || get16(inner)!=0x1000u || get16(inner+2)!=0) return 0;
    if (get32(p)!=r->source || get32(p+4)!=0xa0a0a0a0u || get16(p+8)!=1 ||
        get16(p+10)!=48 || get32(p+12)!=24 || get32(p+16)!=48 ||
        get16(inner+4)!=24 || get16(inner+6)!=2 || get32(inner+20)) return CP_BAD;
    memcpy(reply,body,48);
    put16(reply+26,0x8000u); put16(reply+10,56); put32(reply+16,56); put16(reply+28,32);
    put32(reply+48,r->qid); put32(reply+52,0);
    r->command=0;
    return 56;
}
/* The same 24 byte header family reaches several CP application endpoints; only 0x9059000e
 * has a proven inner tag (0x2001), the others carry tag 0x1000 frames. */
static int cp_app_routed(cp_u32 qid)
{
    return qid==CP_APP_QID || qid==0x91670464u ||
           (qid>=0x90580000u && qid<=0x905affffu && qid!=CP_ADF_QID);
}
static int cp_app_dispatch(struct cp_state *s,struct cp_record *r,void *body,int size,
                           const struct cp_ops *o,void *c,int strict)
{
    unsigned char reply[512];
    unsigned char *p=body,*inner=p+24;
    unsigned command;
    /* One channel, many commands: 36 byte 0x0116 and 52 byte 0x0205 were both observed,
     * so the family is 24 byte header + inner block whose length is size-24. */
    if (size<36 || size>(int)sizeof reply || get32(p)!=r->source || get32(p+4)!=0xa0a0a0a0u ||
        get16(p+8)!=1 || get16(p+10)!=(unsigned)size || get32(p+12)!=24 ||
        get32(p+16)!=(unsigned)size || get16(inner+4)!=(unsigned)(size-24) ||
        (strict && (get16(inner)!=0x2001u || get16(inner+6)!=1)))
        return CP_BAD;
    command=get16(inner+2);
    memset(reply,0,sizeof reply);
    memcpy(reply,body,(size_t)size);
    put16(reply+24+2,command|0x8000u);
    r->command=command;
    if (!strict) {
        int pin_bytes=cp_get_pin_reply(r,body,size,reply);
        if (pin_bytes<0) return pin_bytes;
        if (pin_bytes) {
            int drc=deliver(s,r,reply,(unsigned)pin_bytes,s->phase,1,o,c,body);
            r->release_stage=drc ? -10 : 9;
            return drc;
        }
    }
    {
        int drc=deliver(s,r,reply,(unsigned)size,s->phase,1,o,c,body);
        /* -10 names a deliver failure on this channel so the refusal is observable. */
        r->release_stage=drc ? -10 : 9;
        return drc;
    }
}
static int hdmi_dispatch(struct cp_state *s,const struct cp_actor *a,struct cp_record *r,
                         void *body,int size,const struct cp_ops *o,void *c)
{
    unsigned char reply[400]={0},*p=body,*inner=p;
    struct cp_hdmi_values before,after;
    unsigned bytes=12, generic, generic_prev_count=0, generic_prev_index=0,i;
    struct cp_hdmi_generic_entry generic_prev={0};
    cp_u32 generic_key=0,generic_value=0;
    cp_u64 generic_prev_writes=0;
    int rc, adf_echo, hdmi_echo, adf_tag=0, adf_path=0,adf_fixed=0,level=r->qid==CP_LEVEL_QID;
    int oneway=r->qid==CP_ONEWAY_QID;
    if (!oneway && (r->source<0x81cf6000u || r->source>0x81cf6fffu)) return cp_record_fail(s,r,CP_BAD);
    {
        int pin_bytes=cp_get_pin_reply(r,body,size,reply);
        if (pin_bytes<0) return cp_record_fail(s,r,pin_bytes);
        if (pin_bytes) {
            rc=cp_hdmi_readback(s,&before);
            if (rc) return cp_record_fail(s,r,rc);
            r->control_before=before; r->control_after=before;
            if (!s->owner_bound) { s->owner=*a; s->owner_bound=1; }
            s->pending=1;
            rc=deliver(s,r,reply,(unsigned)pin_bytes,s->phase,0,o,c,body);
            s->pending=0;
            if (rc) return cp_record_fail(s,r,rc);
            s->last=*r; return 0;
        }
    }
    if (oneway) {
        if (size!=4 || get32(p)!=0x58064u) return cp_record_fail(s,r,CP_BAD);
        r->command=get32(p); bytes=4; adf_echo=0; hdmi_echo=0;
    } else if (level) {
        if (size!=48 || (get32(p)!=3 && get32(p)!=4)) return cp_record_fail(s,r,CP_BAD);
        for (i=4;i<48;i++) if (p[i]) return cp_record_fail(s,r,CP_BAD);
        r->command=get32(p); bytes=48; adf_echo=0; hdmi_echo=0;
    } else if (r->qid==CP_ADF_QID) {
        /* ADF format and path writes use a status reply; other admitted shapes retain
         * the existing opaque echo contract, without claiming their business semantics. */
        if (size<32 || size>(int)sizeof reply || get32(p)!=r->source ||
            get32(p+4)!=0xa0a0a0a0u || get16(p+8)!=1 || get16(p+10)!=(unsigned)size ||
            get32(p+12)!=24 || get32(p+16)!=(unsigned)size)
            return cp_record_fail(s,r,CP_BAD);
        inner=p+24; bytes=(unsigned)size; adf_tag=get16(inner);
        if (get16(inner+4)!=(unsigned)size-24u) return cp_record_fail(s,r,CP_BAD);
        if (adf_tag==0x2004u && get16(inner+6)!=1) return cp_record_fail(s,r,CP_BAD);
        r->command=get16(inner+2);
        adf_path=adf_tag==0x2004u && r->command==0x0202u;
        if (adf_path && (size!=36 ||
            (inner[8]!=4 && inner[8]!=5 && inner[8]!=7) ||
            inner[9]>2 || inner[10]>3 || inner[11])) return cp_record_fail(s,r,CP_BAD);
        adf_fixed=adf_tag==0x2004u && r->command==0x0211u;
        if (adf_fixed && (size!=36 || get32(inner+8)!=0x00010100u)) return cp_record_fail(s,r,CP_BAD);
        adf_echo = adf_tag!=0x2004u || (r->command!=0x0304u && !adf_path && !adf_fixed);
        hdmi_echo = 0;
    } else {
        /* The proven HDMI family is a bare 12 byte inner frame; a larger admitted frame
         * carries no model and is echoed with the response bit. */
        if (size<12 || size>(int)sizeof reply) return cp_record_fail(s,r,CP_BAD);
        inner=p; bytes=(unsigned)size; r->command=get16(inner+2);
        adf_echo = 0; hdmi_echo = size!=12;
        if (get16(inner)!=0x2500u || get16(inner+4)!=(unsigned)size || get16(inner+6)!=1 ||
            (r->command<0x0100u || r->command>0x01ffu ||
             (r->command==0x0102u && get32(inner+8)>2u) ||
             (r->command==0x0109u && get32(inner+8)>1u)))
            return cp_record_fail(s,r,CP_BAD);
    }
    rc=cp_hdmi_readback(s,&before); if (rc) return cp_record_fail(s,r,rc);
    r->control_before=before;
    if (!s->owner_bound) { s->owner=*a; s->owner_bound=1; }
    s->pending=1;
    generic = oneway || level || adf_path || adf_fixed || (r->qid==CP_HDMI_QID && !hdmi_echo && r->command!=0x0102u && r->command!=0x0109u);
    if (generic) {
        generic_key=oneway ? CP_ONEWAY_QID : level ? CP_LEVEL_KEY : adf_path ? CP_ADF_PATH_KEY : adf_fixed ? 0x20040211u : r->command;
        generic_value=oneway ? get32(p) : level ? (r->command==3) : get32(inner+8);
        generic_prev_count=s->hdmi.generic_count;
        generic_prev_writes=s->hdmi.generic_writes;
        for (generic_prev_index=0;generic_prev_index<generic_prev_count;generic_prev_index++)
            if (s->hdmi.generic[generic_prev_index].command==generic_key) break;
        if (generic_prev_index<CP_HDMI_GENERIC_MAX) generic_prev=s->hdmi.generic[generic_prev_index];
    }
    r->setter_rc=generic ? cp_hdmi_set_generic(s,generic_key,generic_value) :
        r->qid==CP_ADF_QID ? (adf_echo ? 0 : cp_hdmi_set_format(s,get32(inner+8))) :
        hdmi_echo ? 0 :
        r->command==0x0109u ? cp_hdmi_set_tc_output(s,get32(inner+8)) : cp_hdmi_set_premium(s,inner[8]);
    rc=r->setter_rc;
    if (!rc && generic) {
        cp_u32 readback = 0;
        rc = r->readback_rc = cp_hdmi_get_generic(s, generic_key, &readback);
        if (!rc && readback != generic_value) rc = CP_BAD;
        /* The premium/TC fields are untouched by a generic parameter; deliver() re-reads them. */
        r->control_after = before;
    } else if (!rc && (adf_echo || hdmi_echo)) {
        r->control_after = before;
    } else if (!rc) {
        r->readback_rc=cp_hdmi_readback(s,&after); rc=r->readback_rc;
        if (!rc) r->control_after=after;
        if (!rc && (r->qid==CP_ADF_QID ? after.format!=get32(inner+8) :
            r->command==0x0109u ? (after.tc_known!=1 || after.tc_output!=get32(inner+8)) :
            (after.raw!=inner[8] || after.selector!=(inner[8]==1 ? 1u : inner[8]==2 ? 2u : 0u))))
            rc=CP_BAD;
    }
    if (!rc && oneway) {
        r->request_owner=CP_OWNER_PROVIDER;
        r->request_free_rc=o->release(c,r->qid,body); rc=r->request_free_rc;
        if (!rc) { r->request_owner=CP_OWNER_FREED; s->request_frees++; s->hdmi.commits++; }
    } else if (!rc) {
        unsigned char *out=reply;
        if (level) {
            /* Control only: no angle samples, accuracy, or sensor-ready claim. */
            memcpy(reply,body,48); put32(reply+40,0);
        } else if (r->qid==CP_ADF_QID && adf_echo) {
            memcpy(reply,body,(size_t)size); put16(reply+26,r->command|0x8000u);
        } else if (hdmi_echo) {
            memcpy(reply,body,(size_t)size); put16(reply+2,r->command|0x8000u);
        } else {
            if (r->qid==CP_ADF_QID) {
                put32(reply+4,0xa0a0a0a0u); put16(reply+8,1); put16(reply+10,36);
                put32(reply+12,24); put32(reply+16,36); out=reply+24;
            }
            put16(out,r->qid==CP_ADF_QID ? 0x2004 : 0x2500);
            put16(out+2,r->command|0x8000u); put16(out+4,12); put16(out+6,1);
        }
        rc=deliver(s,r,reply,bytes,s->phase,0,o,c,body);
    }
    if (rc && !r->published) {
        if (generic) {
            if (generic_prev_index<CP_HDMI_GENERIC_MAX) s->hdmi.generic[generic_prev_index]=generic_prev;
            s->hdmi.generic_count=generic_prev_count;
            s->hdmi.generic_writes=generic_prev_writes;
            r->rollback_rc = 0;
        } else r->rollback_rc=cp_hdmi_restore(s,&before);
        if (r->rollback_rc) { r->control_uncertain=1; rc=r->rollback_rc; }
    }
    s->pending=0;
    if (rc) return cp_record_fail(s,r,rc);
    s->last=*r;
    return 0;
}
int cp_dispatch(struct cp_state *s,const struct cp_actor *a,int synchronous,
                cp_u32 qid,cp_u32 source,void *body,int size,const struct cp_ops *o,void *c)
{
    struct cp_record r;
    enum cp_phase next;
    unsigned char before[20],header[20],reply_data[24]={0};
    unsigned bytes=0; int changed=0,rc,original_rc;
    if (cp_display_routed(s,qid)) return cp_display_route(s,synchronous,qid,body,o,c);
    if (cp_mp_routed(s,qid)) return cp_mp_dispatch(s,a,synchronous,qid,source,body,size,o,c);
    if (cp_imaging_routed(s,qid)) return cp_imaging_dispatch(s,a,synchronous,qid,source,body,size,o,c);
    if (cp_cec_routed(s,qid)) return cp_cec_dispatch(s,a,synchronous,qid,source,body,size,o,c);
    if (cp_selector_routed(s,qid) && body && size >= 4 && get16((unsigned char *)body+2)==0x4037)
        return cp_selector_dispatch(s,a,synchronous,qid,source,body,size,o,c);
    if (cp_release_routed(s,qid)) return cp_release_dispatch(s,a,synchronous,qid,source,body,size,o,c);
    if (!s || !ops_valid(o)) return CP_BAD;
    cp_record_start(s,&r,a,synchronous,qid,source,body,size);
    if (!cp_endpoint_supported(s,qid)) {
        /* Public is a bus-wide entry; an unrelated endpoint cannot poison this table. */
        r.error=CP_BAD; s->unknown++; s->rejected++;
        if (synchronous) s->synchronous_rejected++;
        if (r.request_owner==CP_OWNER_CALLER) s->caller_retained++;
        if (!s->first_outside.sequence) s->first_outside=r;
        s->last=r;
        return CP_BAD;
    }
    if (s->quarantined) return cp_record_fail(s,&r,CP_QUARANTINED);
    if (s->pending) return cp_record_fail(s,&r,CP_BUSY);
    if (synchronous) { s->synchronous_rejected++; return cp_record_fail(s,&r,CP_BAD); }
    if (!body || !actor_valid(a) || s->phase==CP_UNBOUND ||
        (s->owner_bound && !cp_actor_equal(&s->owner,a))) return cp_record_fail(s,&r,CP_BAD);
    if (qid==CP_HDMI_QID || qid==CP_ADF_QID || qid==CP_LEVEL_QID || qid==CP_ONEWAY_QID) return hdmi_dispatch(s,a,&r,body,size,o,c);
    if (qid==DA_QID) {
        rc=cp_dmm_dispatch(s,a,&r,body,size,o,c);
        if (rc) return cp_record_fail(s,&r,rc);
        s->last=r; return 0;
    }
    next=s->phase;
    if (qid==CP_QID) {
        if (size!=24 || source<0x80306000u || source>0x80306fffu || get32(body) ||
            get64((unsigned char *)body+8) || get64((unsigned char *)body+16)) return cp_record_fail(s,&r,CP_BAD);
        if (r.command==0x1000 && s->phase==CP_BOUND) {
            next=CP_ADDRESS_SENT; bytes=16; put64(reply_data+8,s->lease.logical);
        } else if (r.command==0x1001 && s->phase==CP_ADDRESS_SENT && !s->producers && !s->borrowers) {
            next=CP_STOPPED; bytes=8;
        } else if (r.command==0x1002 && s->phase==CP_HEADER_SYNCED) {
            next=CP_ENABLED; bytes=8;
        } else { s->unknown++; return cp_record_fail(s,&r,CP_BAD); }
        put32(reply_data,1); put32(reply_data+4,r.command);
    } else if (cp_app_routed(qid)) {
        rc=cp_app_dispatch(s,&r,body,size,o,c,qid==CP_APP_QID);
        if (rc) return cp_record_fail(s,&r,rc);
        s->last=r; return 0;
    } else if (qid==CP_SYNC_QID) {
        if (size!=4096 || source!=CP_SYNC_SOURCE || s->phase!=CP_STOPPED ||
            get64(body)!=s->lease.logical || get64((unsigned char *)body+8)!=1 ||
            memcmp((unsigned char *)body+16,empty,20)) return cp_record_fail(s,&r,CP_BAD);
        next=CP_HEADER_SYNCED; bytes=24;
    } else { s->unknown++; return cp_record_fail(s,&r,CP_BAD); }
    if (!s->owner_bound && (r.command!=0x1000 || qid!=CP_QID)) return cp_record_fail(s,&r,CP_BAD);
    rc=read_twice(o,c,before); if (rc) return cp_record_fail(s,&r,rc);
    if (((s->phase==CP_BOUND || s->phase==CP_ADDRESS_SENT || s->phase==CP_STOPPED) && memcmp(before,initial,20)) ||
        (s->phase==CP_HEADER_SYNCED && memcmp(before,empty,20))) return cp_record_fail(s,&r,CP_BAD);
    if (!s->owner_bound) { s->owner=*a; s->owner_bound=1; }
    s->pending=1;
    if (qid==CP_SYNC_QID) {
        changed=1;
        rc=o->write(c,0,(unsigned char *)body+16,20);
        if (!rc) rc=read_twice(o,c,header);
        if (!rc && memcmp(header,empty,20)) rc=CP_BAD;
        if (rc) goto rollback;
        memcpy(reply_data,header,20);
    }
    rc=deliver(s,&r,reply_data,bytes,next,1,o,c,body);
    if (rc && !r.published) goto rollback;
    s->pending=0;
    if (rc) return cp_record_fail(s,&r,rc);
    s->last=r;
    /* CAP is irrevocably delivered; cold failures retain their separate producer ledger. */
    if (qid==CP_QID && r.command==0x1002) cp_cold_after_cap_enable(s,a,o,c);
    return 0;
rollback:
    original_rc=rc;
    if (changed) {
        r.rollback_rc=o->write(c,0,before,20);
        if (!r.rollback_rc) r.rollback_rc=read_twice(o,c,header);
        if (!r.rollback_rc && memcmp(header,before,20)) r.rollback_rc=CP_BAD;
        if (r.rollback_rc) { r.table_uncertain=1; rc=r.rollback_rc; }
    }
    if (!rc) rc=original_rc;
    s->pending=0;
    return cp_record_fail(s,&r,rc);
}
