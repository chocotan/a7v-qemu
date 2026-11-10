/* SPDX-License-Identifier: GPL-2.0-only */
#include "mp_state.h"
#ifdef __KERNEL__
#include <linux/sched.h>
#else
#include <unistd.h>
#endif

int cp_imaging_routed(const struct cp_state *s, cp_u32 qid)
{ return s && s->imaging.enabled && qid == CP_IMAGING_QID; }

static unsigned short area_u16(const unsigned char *p)
{ return (unsigned short)((unsigned)p[0] | ((unsigned)p[1] << 8)); }

static void area_fields(struct cp_imaging_4022 *p, const unsigned char *r)
{
    p->af_area = r[8];
    p->spot_x = area_u16(r + 10);
    p->spot_y = area_u16(r + 12);
    p->focus_area_local_num = area_u16(r + 14);
    p->focus_area_semiwide_num = area_u16(r + 16);
    p->focus_area_semimulti_num = area_u16(r + 18);
    p->focus_area_semiwide_num_ex = area_u16(r + 20);
    p->spot_size = r[22];
    p->tracking_mode = r[23];
    p->horizontal_and_vertical_state = r[24];
    p->registered_state = r[25];
    p->custom_mr_execution_state = r[26];
    p->custom_mr_recall_checkbox_status = r[27];
    p->frame_width = area_u16(r + 28);
    p->frame_height = area_u16(r + 30);
}
static void area_readback(const struct cp_imaging_4022 *p, struct cp_imaging_4022 *out)
{
    *out = *p;
    out->af_area = p->af_area;
    out->spot_x = p->spot_x;
    out->spot_y = p->spot_y;
    out->focus_area_local_num = p->focus_area_local_num;
    out->focus_area_semiwide_num = p->focus_area_semiwide_num;
    out->focus_area_semimulti_num = p->focus_area_semimulti_num;
    out->focus_area_semiwide_num_ex = p->focus_area_semiwide_num_ex;
    out->spot_size = p->spot_size;
    out->tracking_mode = p->tracking_mode;
    out->horizontal_and_vertical_state = p->horizontal_and_vertical_state;
    out->registered_state = p->registered_state;
    out->custom_mr_execution_state = p->custom_mr_execution_state;
    out->custom_mr_recall_checkbox_status = p->custom_mr_recall_checkbox_status;
    out->frame_width = p->frame_width;
    out->frame_height = p->frame_height;
    out->state_804 = p->state_804;
    out->value_89c = p->value_89c;
    out->gate = p->gate;
    out->clear_state = p->clear_state;
    out->change_counter = p->change_counter;
}
static int area_guard(const struct cp_state *s)
{
    const struct cp_imaging_4022 *p = &s->imaging.block4022;
    return p->owner == s && p->generation == s->lease.generation &&
        p->instance_generation == s->instance_generation &&
        p->resource == (cp_u64)(unsigned long)p && p->origin == CP_IMAGING_4022_ORIGIN &&
        p->fields_known == CP_IMAGING_4022_FIELDS_KNOWN && p->gate_known == 1 &&
        p->clear_state_known == 1 && p->change_counter_known == 1 && p->gate == 0 &&
        p->state_804_known == 1 && p->value_89c_known == 1 &&
        p->initial_writes == 20 && p->initial_readbacks == 20 &&
        p->post_handler_event_pending <= 1 && !p->route_record_sent && !p->checker_executed &&
        !p->resource_completed && !p->downstream_applied ? 0 : CP_BAD;
}
static int area_bind(struct cp_state *s)
{
    static const unsigned char zero[32];
    struct cp_imaging_4022 expected = {0}, actual;
    struct cp_imaging_4022 *p = &s->imaging.block4022;
    expected.owner = p->owner = s;
    expected.generation = p->generation = s->lease.generation;
    expected.instance_generation = p->instance_generation = s->instance_generation;
    expected.resource = p->resource = (cp_u64)(unsigned long)p;
    expected.origin = p->origin = CP_IMAGING_4022_ORIGIN;
    /* These 18 real writes initialize only this new local resource. */
    area_fields(p, zero);
    p->state_804 = 0;
    p->value_89c = 0;
    p->gate = p->clear_state = p->change_counter = 0;
    expected.initial_writes = p->initial_writes = 20;
    area_readback(p, &actual);
    if (memcmp(&actual, &expected, sizeof(actual))) return CP_BAD;
    p->initial_readbacks = 20;
    p->fields_known = CP_IMAGING_4022_FIELDS_KNOWN;
    p->gate_known = p->clear_state_known = p->change_counter_known = 1;
    p->state_804_known = p->value_89c_known = 1;
    return area_guard(s);
}

int cp_imaging_bind(struct cp_state *s, const char *profile)
{
    static const struct cp_imaging_state fresh;
    unsigned i;
    if (!s || !profile || (strcmp(profile, CP_IMAGING_DISABLED) && strcmp(profile, CP_IMAGING_PROFILE)) ||
        s->phase != CP_BOUND || !s->lease.generation || s->owner_bound || s->requests ||
        s->pending || s->quarantined || s->lease_published ||
        memcmp(&s->imaging, &fresh, sizeof(fresh))) return CP_BAD;
    if (!strcmp(profile, CP_IMAGING_DISABLED)) return 0;
    if (s->bulk4063.owner || s->bulk4063.generation || s->bulk4063.instance_generation ||
        s->bulk4063.submitted || s->bulk4063.readback_bytes || s->bulk4063.queued ||
        s->bulk4063.uncertain || s->bulk4063.bytes) return CP_BAD;
    for (i=0;i<sizeof(s->bulk4063.wire);i++)
        if (s->bulk4063.wire[i] || s->bulk4063.verified[i]) return CP_BAD;
    s->imaging.owner = s;
    s->imaging.generation = s->lease.generation;
    s->imaging.instance_generation = s->instance_generation;
    s->imaging.enabled = 1;
    s->imaging.tracking.owner = s;
    s->imaging.tracking.generation = s->lease.generation;
    s->imaging.tracking.instance_generation = s->instance_generation;
    s->imaging.tracking.resource = (cp_u64)(unsigned long)&s->imaging.tracking;
    s->imaging.tracking.origin = CP_IMAGING_TRACKING_ORIGIN;
    s->imaging.tracking.mode = 0;
    s->imaging.tracking.initial_writes = 1;
    if (s->imaging.tracking.mode != 0 || s->imaging.tracking.mode != 0) {
        s->imaging = fresh;
        return CP_BAD;
    }
    s->imaging.tracking.mode_known = 1;
    s->imaging.tracking.initial_readbacks = 1;
    /* New local functional counter, explicitly not the original Sony byte. */
    s->imaging.direct_zoom.raw = 0;
    s->imaging.direct_zoom.known = 1;
    s->imaging.direct_zoom_origin = CP_IMAGING_DIRECT_ZOOM_ORIGIN;
    s->imaging.direct_zoom_initial_writes = 1;
    if (s->imaging.direct_zoom.raw != 0 || s->imaging.direct_zoom.raw != 0) {
        s->imaging = fresh;
        return CP_BAD;
    }
    s->imaging.direct_zoom_initial_readbacks = 1;
    s->imaging.parameter_mode.raw = 1;
    s->imaging.parameter_mode.known = 1;
    s->imaging.parameter_mode_origin = CP_IMAGING_PARAMETER_MODE_ORIGIN;
    s->imaging.parameter_mode_initial_writes = 1;
    if (s->imaging.parameter_mode.raw != 1 || s->imaging.parameter_mode.raw != 1) {
        s->imaging = fresh;
        return CP_BAD;
    }
    s->imaging.parameter_mode_initial_readbacks = 1;
    s->imaging.callback.origin = CP_IMAGING_CALLBACK_ORIGIN;
    if (area_bind(s)) {
        s->imaging = fresh;
        return CP_BAD;
    }
    s->bulk4063.owner=s;
    s->bulk4063.generation=s->lease.generation;
    s->bulk4063.instance_generation=s->instance_generation;
    return 0;
}

static int actor_current(const struct cp_actor *a)
{
#ifdef __KERNEL__
    return a && a->tgid == (cp_u32)current->tgid;
#else
    return a && a->tgid == (cp_u32)getpid();
#endif
}
static int guard(const struct cp_state *s, const struct cp_actor *a)
{
    return s->imaging.enabled && s->imaging.owner == s && s->phase != CP_UNBOUND &&
        s->lease.generation && s->imaging.generation == s->lease.generation &&
        s->imaging.instance_generation == s->instance_generation &&
        cp_actor_equal(a, a) && actor_current(a) &&
        (!s->owner_bound || cp_actor_equal(a, &s->owner)) ? 0 : CP_BAD;
}
static int interrupted(struct cp_state *s, const struct cp_ops *o, void *c)
{
    int rc = o->interrupted(c);
    return rc || s->quarantined ? CP_QUARANTINED : 0;
}
static int metadata(const struct cp_ops *o, void *c, void *body, int expected_bytes)
{
    cp_u32 source = 0;
    int bytes = 0, rc = o->message_info(c, body, &source, &bytes);
    return rc ? rc : source == CP_IMAGING_SOURCE && bytes == expected_bytes ? 0 : CP_BAD;
}
static int aliases_state(const struct cp_state *s, const void *body, unsigned bytes)
{
    unsigned long x = (unsigned long)body, y = (unsigned long)s;
    return x > (unsigned long)-1 - bytes || (x <= y ? y - x < bytes : x - y < sizeof(*s));
}
static int tracking_inventory(struct cp_state *s, const struct cp_actor *a,
                              const struct cp_ops *o, void *c)
{
    static const cp_u32 header[5] = {1024, 1023, 1023, 1023, 0};
    struct cp_mp_state *m = s->mp;
    const struct cp_imaging_tracking *t = &s->imaging.tracking;
    struct mpc_control control, again;
    struct mps_value value;
    struct cp_hdmi_values hdmi;
    struct da_identity audio;
    unsigned char chunk[256];
    unsigned i, pass;
    cp_u64 at;
    int rc;
    if (!o->read || !o->dmm_identity || !m || s->phase != CP_ENABLED || !s->lease_published ||
        !s->owner_bound || s->producers || s->borrowers || guard(s, a) ||
        t->owner != s || t->generation != s->lease.generation ||
        t->instance_generation != s->instance_generation ||
        t->resource != (cp_u64)(unsigned long)t || t->origin != CP_IMAGING_TRACKING_ORIGIN ||
        t->mode_known != 1 || t->mode != 0 || t->mode != 0 ||
        t->initial_writes != 1 || t->initial_readbacks != 1 ||
        t->dequeued || t->processed || t->completed || t->post_handler_event_pending > 1 ||
        m->enabled != 1 || m->pending || m->quarantined || m->parent != s ||
        memcmp(&m->lease, &s->lease, sizeof(m->lease)))
        return CP_BAD;
    /* The AP can submit the tracking job before registering the MP models; before bind there
     * is no registry to cross-check, so only the two real CAP-table passes are evidence. */
    if (m->bound && (!cp_actor_equal(a, &m->actor) ||
        m->identity.instance != s->audio.identity.instance ||
        m->identity.generation != s->lease.generation || m->identity.actor != a->leader_cookie ||
        m->control_owner.instance != m->identity.instance ||
        m->control_owner.generation != m->identity.generation ||
        m->control_owner.actor != m->identity.actor ||
        !mps_identity_equal(&m->registry.identity, &m->identity) ||
        m->registry.profile != MPS_VIRTUAL_UI_SPARSE || m->registry.fullsync_flag != 1))
        return CP_BAD;
    rc = cp_hdmi_readback(s, &hdmi);
    if (!rc) rc = o->dmm_identity(c, &audio);
    if (!rc && memcmp(&audio, &s->audio.identity, sizeof(audio))) rc = CP_BAD;
    if (m->bound) {
        if (!rc) rc = mpc_readback(&m->control, &m->control_owner, &control);
        if (!rc) rc = mpc_readback(&m->control, &m->control_owner, &again);
        if (!rc && (memcmp(&control, &again, sizeof(control)) || control.pending_actions ||
            control.reserved || control.current_state != m->registry.control_state)) rc = CP_BAD;
        if (rc) return rc;
        for (i = 0; i < MPS_PRIMARY_SLOTS; i++) {
            if (i == 7 || i == 10 || i == 11 || i == 12) {
                rc = mps_readback(&m->registry, &m->identity, i, &value);
                if (rc) return rc;
            } else if (m->registry.slots[i].presence !=
                (mps_payload_size(i) ? MPS_SLOT_UNREGISTERED : MPS_SLOT_ABSENT) ||
                m->registry.slots[i].bytes) return CP_BAD;
        }
        rc = mps_no_frame_read(&m->no_frame, 7, &m->model_work.first);
        if (!rc) rc = mps_no_frame_read(&m->no_frame, 7, &m->model_work.second);
        if (!rc) rc = mps_readback(&m->registry, &m->identity, 7, &value);
        if (!rc && (memcmp(&m->model_work.first, &m->model_work.second, sizeof(m->model_work.first)) ||
            !mps_identity_equal(&m->model_work.first.identity, &m->identity) ||
            m->model_work.first.model != 7 || m->model_work.first.bytes != 8 ||
            m->model_work.first.known[0] != 0xff || value.origin != MPS_FUNCTIONAL_SOURCE ||
            value.resource != m->model_work.first.resource || value.revision != m->model_work.first.revision ||
            memcmp(value.payload, m->model_work.first.payload, 8))) rc = CP_BAD;
        if (rc) return rc;
    }
    for (pass = 0; pass < 2; pass++) {
        rc = o->read(c, 0, chunk, sizeof(header));
        if (rc) return rc;
        if (memcmp(chunk, header, sizeof(header))) return CP_BAD;
        for (at = sizeof(header); at < CP_TABLE_BYTES; at += sizeof(chunk)) {
            rc = o->read(c, at, chunk, sizeof(chunk));
            if (rc) return rc;
            for (i = 0; i < sizeof(chunk); i++) if (chunk[i]) return CP_BAD;
        }
    }
    if (s->quarantined || m->quarantined) return CP_QUARANTINED;
    if (m->bound) {
        rc = mps_no_frame_read(&m->no_frame, 7, &m->model_work.second);
        if (!rc) rc = mpc_readback(&m->control, &m->control_owner, &again);
        if (!rc) rc = mps_readback(&m->registry, &m->identity, 7, &value);
        if (!rc && (memcmp(&m->model_work.first, &m->model_work.second, sizeof(m->model_work.first)) ||
            memcmp(&control, &again, sizeof(control)) ||
            value.origin != MPS_FUNCTIONAL_SOURCE || value.resource != m->model_work.first.resource ||
            value.revision != m->model_work.first.revision ||
            memcmp(value.payload, m->model_work.first.payload, 8))) rc = CP_BAD;
        if (rc) return rc;
        for (i = 0; i < MPS_PRIMARY_SLOTS; i++)
            if (i != 7 && i != 10 && i != 11 && i != 12 &&
                (m->registry.slots[i].presence !=
                 (mps_payload_size(i) ? MPS_SLOT_UNREGISTERED : MPS_SLOT_ABSENT) ||
                 m->registry.slots[i].bytes)) return CP_BAD;
        if (!cp_actor_equal(a, &m->actor) || m->identity.instance != s->audio.identity.instance ||
            m->identity.generation != s->lease.generation || m->identity.actor != a->leader_cookie ||
            !mps_identity_equal(&m->no_frame.identity, &m->identity) ||
            !mps_identity_equal(&m->registry.identity, &m->identity) ||
            m->registry.profile != MPS_VIRTUAL_UI_SPARSE || m->registry.fullsync_flag != 1 ||
            m->no_frame.available_frames || m->no_frame.held_buffers) return CP_BAD;
    }
    return guard(s, a) || m->enabled != 1 || m->pending || m->quarantined ||
        m->parent != s || memcmp(&m->lease, &s->lease, sizeof(m->lease)) ||
        t->mode_known != 1 || t->mode != 0 ||
        t->owner != s || t->resource != (cp_u64)(unsigned long)t ||
        t->generation != s->lease.generation || t->instance_generation != s->instance_generation ||
        t->origin != CP_IMAGING_TRACKING_ORIGIN ? CP_BAD : 0;
}
/* Width-specific volatile loads are independent of the request and expected image. */
static void readback(const struct cp_state *s, struct cp_imaging_state *out)
{
    unsigned i;
    *out = s->imaging;
    out->word40b8.raw = s->imaging.word40b8.raw;
    out->word402a.raw = s->imaging.word402a.raw;
    out->word40af.raw = s->imaging.word40af.raw;
    out->word4043.raw = s->imaging.word4043.raw;
    out->face_detection_override.raw = s->imaging.face_detection_override.raw;
    out->direct_zoom.raw = s->imaging.direct_zoom.raw;
    out->parameter_mode.raw = s->imaging.parameter_mode.raw;
    out->policy416f.enabled=s->imaging.policy416f.enabled;
    out->policy416f.mode=s->imaging.policy416f.mode;
    for (i = 0; i < sizeof(out->callback.work); i++)
        out->callback.work[i] = ((const volatile unsigned char *)s->imaging.callback.work)[i];
    out->block401c.accumulator.raw = s->imaging.block401c.accumulator.raw;
    for (i = 0; i < 6; i++) out->block401c.fields[i].raw = s->imaging.block401c.fields[i].raw;
    area_readback(&s->imaging.block4022, &out->block4022);
    out->tracking.mode = s->imaging.tracking.mode;
    for (i = 0; i < sizeof(out->tracking.work); i++)
        out->tracking.work[i] = ((const volatile unsigned char *)s->imaging.tracking.work)[i];
    out->common_dirty = s->imaging.common_dirty;
}
static int verify(const struct cp_state *s, const struct cp_imaging_state *expected)
{
    struct cp_imaging_state actual;
    readback(s, &actual);
    return memcmp(&actual, expected, sizeof(actual)) ? CP_BAD : 0;
}

struct param_change { cp_u32 before, after; };
static cp_u32 param_value(const struct cp_imaging_param_field *field, const unsigned char *raw)
{
    cp_u32 value = 0;
    unsigned i;
    for (i = 0; i < field->read_bytes; i++) value |= (cp_u32)raw[field->msg_off + i] << (8 * i);
    if (field->sign && field->read_bytes < 4 &&
        (value & (1u << (8 * field->read_bytes - 1))))
        value |= (cp_u32)-1 << (8 * field->read_bytes);
    if (field->write_bytes < 4) value &= (1u << (8 * field->write_bytes)) - 1;
    return value;
}
static int param_verify(const struct cp_state *s, const struct cp_imaging_param_entry *param,
                        const struct param_change *changes, int applied, cp_u64 revision,
                        cp_u64 writes, cp_u32 command)
{
    const struct cp_imaging_param_field *fields;
    unsigned i;
    if (!param) return 0;
    fields = cp_imaging_param_fields(param);
    for (i = 0; i < param->count; i++)
        if (((const volatile cp_u32 *)s->params.value)[fields[i].slot] !=
            (applied ? changes[i].after : changes[i].before)) return CP_BAD;
    return s->params.revision != revision || s->params.writes != writes ||
        s->params.last_command != command ? CP_BAD : 0;
}

static int bulk4139_dispatch(struct cp_state *s,const struct cp_actor *a,struct cp_record *r,
                             void *body,int bytes,const struct cp_ops *o,void *c)
{
    struct cp_imaging_bulk before;
    struct cp_imaging_state prior;
    unsigned char payload[208];
    unsigned i;
    int rc;
    if (!o || !o->release || !o->interrupted || !o->message_info || !body || bytes!=216 ||
        r->source!=CP_IMAGING_SOURCE || r->raw[0]!=5 || r->raw[1] ||
        aliases_state(s,body,216) || guard(s,a) || s->bulk4139.copied>1 ||
        s->bulk4139.revision==(cp_u64)-1 || s->imaging.accepted==(cp_u64)-1 ||
        s->imaging.handler_effects==(cp_u64)-1 || s->imaging.readbacks>(cp_u64)-3 ||
        s->imaging.dirty_revision==(cp_u64)-1 || s->request_frees==(cp_u64)-1)
        return cp_record_fail(s,r,CP_BAD);
    before=s->bulk4139;prior=s->imaging;
    memcpy(payload,(unsigned char *)body+8,sizeof payload);
    s->pending=1;
    rc=metadata(o,c,body,bytes);
    if (!rc) rc=interrupted(s,o,c);
    if (!rc) rc=guard(s,a);
    if (!rc) rc=verify(s,&prior);
    if (!rc && (memcmp(&before,&s->bulk4139,sizeof before) || memcmp(body,r->raw,8) ||
        memcmp((unsigned char *)body+8,payload,sizeof payload))) rc=CP_BAD;
    if (!rc) {
        for (i=0;i<sizeof payload;i++) ((volatile unsigned char *)s->bulk4139.data)[i]=payload[i];
        s->bulk4139.copied=1;s->bulk4139.revision++;
        r->setter_rc=0;
        for (i=0;i<sizeof payload;i++)
            if (((const volatile unsigned char *)s->bulk4139.data)[i]!=payload[i]) rc=CP_BAD;
    }
    if (!rc) rc=metadata(o,c,body,bytes);
    if (!rc) rc=interrupted(s,o,c);
    if (!rc) rc=guard(s,a);
    if (!rc) rc=verify(s,&prior);
    if (!rc && (s->bulk4139.copied!=1 || s->bulk4139.revision!=before.revision+1 ||
        memcmp(s->bulk4139.data,payload,sizeof payload) || memcmp(body,r->raw,8) ||
        memcmp((unsigned char *)body+8,payload,sizeof payload))) rc=CP_BAD;
    r->readback_rc=rc;
    if (!rc) {
        r->request_owner=CP_OWNER_PROVIDER;
        rc=r->request_free_rc=o->release(c,r->qid,body);
        if (!rc) { r->request_owner=CP_OWNER_FREED;s->request_frees++; }
        else r->request_owner=CP_OWNER_UNCERTAIN;
    }
    if (!rc) rc=interrupted(s,o,c);
    if (!rc) rc=guard(s,a);
    if (!rc) rc=verify(s,&prior);
    if (rc) {
        s->bulk4139=before;s->imaging=prior;
        r->rollback_rc=memcmp(&s->bulk4139,&before,sizeof before)?CP_BAD:0;
    } else {
        s->imaging.common_dirty=1;s->imaging.dirty_pending=1;s->imaging.dirty_revision++;
        s->imaging.post_handler_event_pending=1;s->imaging.handler_effects++;
        s->imaging.readbacks+=2;s->imaging.accepted++;
        if (!s->owner_bound) { s->owner=*a;s->owner_bound=1; }
    }
    s->pending=0;
    if (rc) return cp_record_fail(s,r,rc);
    s->last=*r;return 0;
}

static int bulk4063_guard(const struct cp_state *s,const struct cp_actor *a)
{
    return guard(s,a) || s->phase!=CP_ENABLED || !s->lease_published || !s->owner_bound ||
        !cp_actor_equal(&s->owner,a) || s->bulk4063.owner!=s || s->bulk4063.generation!=s->lease.generation ||
        s->bulk4063.instance_generation!=s->instance_generation ? CP_BAD:0;
}
static int bulk4063_dispatch(struct cp_state *s,const struct cp_actor *a,struct cp_record *r,
                             void *body,int bytes,const struct cp_ops *o,void *c)
{
    unsigned i;
    int rc,request_released=0;
    if (!o || !o->release || !o->message_info || !o->interrupted || !body || bytes!=2700 ||
        r->raw_bytes!=8 || r->raw[0]!=5 || r->raw[1] || r->source!=CP_IMAGING_SOURCE ||
        aliases_state(s,body,2700) || bulk4063_guard(s,a) || s->request_frees==(cp_u64)-1)
        return cp_record_fail(s,r,CP_BAD);
    /* shortcut: one full pending aggregate; add its real typed consumer before a second submission. */
    if (s->bulk4063.queued) return cp_record_fail(s,r,CP_BUSY);
    if (s->bulk4063.uncertain || s->bulk4063.bytes || s->bulk4063.submitted || s->bulk4063.readback_bytes)
        return cp_record_fail(s,r,CP_BAD);
    for (i=0;i<2700;i++) if (s->bulk4063.wire[i] || s->bulk4063.verified[i])
        return cp_record_fail(s,r,CP_BAD);
    s->pending=1;
    rc=metadata(o,c,body,bytes);
    if (!rc) rc=interrupted(s,o,c);
    if (!rc) rc=bulk4063_guard(s,a);
    if (!rc && memcmp(body,r->raw,8)) rc=CP_BAD;
    if (rc) goto done;
    for (i=0;i<2700;i++) ((volatile unsigned char *)s->bulk4063.wire)[i]=((const unsigned char *)body)[i];
    for (i=0;i<2700;i++) s->bulk4063.verified[i]=((const volatile unsigned char *)s->bulk4063.wire)[i];
    r->setter_rc=0;
    rc=metadata(o,c,body,bytes);
    if (!rc) rc=interrupted(s,o,c);
    if (!rc) rc=bulk4063_guard(s,a);
    if (!rc && (memcmp(body,r->raw,8) || memcmp(s->bulk4063.wire,body,2700) ||
        memcmp(s->bulk4063.verified,body,2700))) rc=CP_BAD;
    r->readback_rc=rc;
    if (rc) goto done;
    r->request_owner=CP_OWNER_PROVIDER;
    rc=r->request_free_rc=o->release(c,r->qid,body);
    if (rc) { r->request_owner=CP_OWNER_UNCERTAIN;s->bulk4063.uncertain=1;goto done; }
    r->request_owner=CP_OWNER_FREED;s->request_frees++;request_released=1;
    rc=interrupted(s,o,c);
    if (!rc) rc=bulk4063_guard(s,a);
    if (!rc && memcmp(s->bulk4063.wire,s->bulk4063.verified,2700)) rc=CP_BAD;
    if (!rc) {
        s->bulk4063.bytes=2700;s->bulk4063.readback_bytes=5400;
        s->bulk4063.submitted=1;s->bulk4063.queued=1;
    }
done:
    if (rc) {
        if (request_released || s->bulk4063.uncertain) { s->bulk4063.uncertain=1;s->bulk4063.bytes=2700; }
        else { memset(s->bulk4063.wire,0,2700);memset(s->bulk4063.verified,0,2700); }
    }
    s->pending=0;
    if (rc) return cp_record_fail(s,r,rc);
    s->last=*r;
    return 0;
}

int cp_imaging_dispatch(struct cp_state *s, const struct cp_actor *a, int sync, cp_u32 qid,
                        cp_u32 source, void *body, int bytes, const struct cp_ops *o, void *c)
{
    struct cp_record r;
    struct cp_imaging_state before, expected;
    struct cp_imaging_word *target = NULL, *next;
    const struct cp_imaging_param_entry *param;
    const struct cp_imaging_param_field *fields = NULL;
    struct param_change changes[CP_IMAGING_PARAM_MAX_FIELDS];
    cp_u64 param_revision = 0, param_writes = 0;
    cp_u32 param_command = 0;
    cp_u64 previous_requests;
    unsigned dirty, block, tracking, shift_reset, direct_zoom, callback, parameter_mode, area, select, policy, changed = 0, clear = 0, i;
    int rc;
    if (!cp_imaging_routed(s, qid)) return CP_BAD;
    previous_requests = s->requests;
    cp_record_start(s, &r, a, sync, qid, source, body, bytes);
    if (s->quarantined) return cp_record_fail(s, &r, CP_QUARANTINED);
    if (s->pending) return cp_record_fail(s, &r, CP_BUSY);
    if (sync) {
        if (s->synchronous_rejected != (cp_u64)-1) s->synchronous_rejected++;
        return cp_record_fail(s, &r, CP_BAD);
    }
    if (r.command==0x4063) return bulk4063_dispatch(s,a,&r,body,bytes,o,c);
    if (cp_imaging_unavailable_bytes(r.command)) {
        static const unsigned char zero[16];
        unsigned expected_bytes=cp_imaging_unavailable_bytes(r.command);
        if (!body || bytes!=(int)expected_bytes || source!=CP_IMAGING_SOURCE || r.raw_bytes<8 ||
            r.raw[0]!=(r.command<0x4000 ? 0 : 5) || r.raw[1] ||
            aliases_state(s,body,expected_bytes) || guard(s,a)) return cp_record_fail(s,&r,CP_BAD);
        if (r.command==0x302c &&
            memcmp((unsigned char *)body+8,zero,expected_bytes-8)) return cp_record_fail(s,&r,CP_BAD);
        if ((r.command==0x4173 || r.command==0x4073) && (((unsigned char *)body)[8]>1 ||
            memcmp((unsigned char *)body+9,zero,3))) return cp_record_fail(s,&r,CP_BAD);
        /* Other source-sized payloads remain opaque: failure is reported without applying them. */
        return cp_imaging_unavailable(s,&r,body,o,c);
    }
    block = r.command == 0x401c;
    tracking = r.command == 0x404e;
    shift_reset = r.command == 0x4043;
    direct_zoom = r.command == 0x409c;
    callback = r.command == 0x4070;
    parameter_mode = r.command == 0x4028;
    area = r.command == 0x4022;
    select = r.command == 0x4023;
    policy = r.command == 0x416f;
    if (r.command==0x4139) return bulk4139_dispatch(s,a,&r,body,bytes,o,c);
    param = block || tracking || shift_reset || direct_zoom || callback || parameter_mode || area || select || policy ?
        NULL : cp_imaging_param_lookup(r.command);
    if (!o || !o->release || !o->interrupted || !o->message_info || !body ||
        (param ? bytes > 40 || (bytes != param->needed && bytes != (param->needed + 3) / 4 * 4) :
         bytes != (tracking || shift_reset || direct_zoom ? 8 : parameter_mode || area ? 32 : block ? 24 : 12)) || source != CP_IMAGING_SOURCE ||
        aliases_state(s, body, (unsigned)bytes) || guard(s, a) || r.raw[0] != 5 || r.raw[1])
        return cp_record_fail(s, &r, CP_BAD);
    if (policy && (r.raw[8]>1 || r.raw[9]>1 || r.raw[10] || r.raw[11] ||
        s->imaging.policy416f.enabled_known>1 || s->imaging.policy416f.mode_known>1 ||
        s->imaging.policy416f.revision==(cp_u64)-1)) return cp_record_fail(s,&r,CP_BAD);
    if (area) {
        static const unsigned char payload[24] = {0, 0, 0x40, 1, 0xf0, 0, 0, 0, 0, 0, 1, 0};
        /* shortcut: exact observed v61 payload, expand only with a verified input contract. */
        if (memcmp(r.raw + 8, payload, sizeof(payload)) || area_guard(s) ||
            s->imaging.block4022.revision == (cp_u64)-1) return cp_record_fail(s, &r, CP_BAD);
    }
    if (select && (area_guard(s) || s->imaging.block4022.revision == (cp_u64)-1))
        return cp_record_fail(s, &r, CP_BAD);
    if (parameter_mode && (s->imaging.parameter_mode.known != 1 || s->imaging.parameter_mode.raw != 1 ||
        s->imaging.parameter_mode_origin != CP_IMAGING_PARAMETER_MODE_ORIGIN ||
        s->imaging.parameter_mode_initial_writes != 1 || s->imaging.parameter_mode_initial_readbacks != 1 ||
        s->imaging.parameter_mode.revision == (cp_u64)-1))
        return cp_record_fail(s, &r, CP_BAD);
    if (callback && (s->imaging.callback.origin != CP_IMAGING_CALLBACK_ORIGIN ||
        s->imaging.callback.queued > 1 || s->imaging.callback.dequeued || s->imaging.callback.processed ||
        s->imaging.callback.completed || s->imaging.callback.post_handler_event_pending > 1 ||
        s->imaging.callback.submitted == (cp_u64)-1))
        return cp_record_fail(s, &r, CP_BAD);
    if (callback && s->imaging.callback.queued) return cp_record_fail(s, &r, CP_BUSY);
    if (callback && (s->imaging.callback.work_bytes || s->imaging.callback.submitted ||
        s->imaging.callback.post_handler_event_pending)) return cp_record_fail(s, &r, CP_BAD);
    if (direct_zoom && (s->imaging.direct_zoom.known != 1 || s->imaging.direct_zoom.raw > 255 ||
        s->imaging.direct_zoom_origin != CP_IMAGING_DIRECT_ZOOM_ORIGIN ||
        s->imaging.direct_zoom_initial_writes != 1 || s->imaging.direct_zoom_initial_readbacks != 1))
        return cp_record_fail(s, &r, CP_BAD);
    if (callback || parameter_mode)
        for (i = 8; i < (unsigned)bytes; i++) if (r.raw[i]) return cp_record_fail(s, &r, CP_BAD);
    if (tracking) {
        /* shortcut: one pending FC job, add its real consumer before accepting another. */
        if (s->imaging.tracking.queued || s->imaging.tracking.work_bytes ||
            s->imaging.tracking.submitted) return cp_record_fail(s, &r, CP_BUSY);
        for (i = 0; i < sizeof(s->imaging.tracking.work); i++)
            if (s->imaging.tracking.work[i]) return cp_record_fail(s, &r, CP_BAD);
    } else if (block) {
        /* shortcut: exact v57 zero16 only, expand with separately verified nonzero semantics. */
        for (i = 8; i < 24; i++)
            if (r.raw[i]) return cp_record_fail(s, &r, CP_BAD);
        if (s->imaging.block401c.known > 1 || s->imaging.block401c.post_handler_event_pending > 1 ||
            s->imaging.block401c.accumulator.known > 1 || s->imaging.block401c.revision == (cp_u64)-1)
            return cp_record_fail(s, &r, CP_BAD);
        for (i = 0; i < 6; i++)
            if (s->imaging.block401c.fields[i].known > 1 ||
                s->imaging.block401c.fields[i].revision == (cp_u64)-1)
                return cp_record_fail(s, &r, CP_BAD);
    } else {
        if (r.command == 0x40b8) target = &s->imaging.word40b8;
        else if (r.command == 0x402a) target = &s->imaging.word402a;
        else if (r.command == 0x40af) target = &s->imaging.word40af;
        else if (r.command == 0x4043) target = &s->imaging.word4043;
        else if (r.command == 0x40ed) target = &s->imaging.face_detection_override;
        else if (r.command == 0x409c) target = &s->imaging.direct_zoom;
        else if (r.command == 0x4070 || r.command == 0x4028 || area || select || policy || param) target = NULL;
        else return cp_record_fail(s, &r, CP_BAD);
        /* shortcut: only observed/AP-produced values, expand with a proved producer contract. */
        if (r.command==0x40ed && (r.raw[9] || r.raw[10] || r.raw[11])) return cp_record_fail(s,&r,CP_BAD);
        if (target && !param && !shift_reset && !direct_zoom && r.command!=0x40ed && ((r.command == 0x40b8 ? r.raw[8] != 0 : r.raw[8] > 1) ||
            r.raw[9] || r.raw[10] || r.raw[11] ||
            (r.command != 0x402a && (r.raw[4] || r.raw[5] || r.raw[6] || r.raw[7]))))
            return cp_record_fail(s, &r, CP_BAD);
    }
    dirty = param ? cp_imaging_param_dirty(r.command) : r.command != 0x402a && !tracking;
    if (param) {
        if (s->params.revision == (cp_u64)-1 || s->params.writes > (cp_u64)-1 - param->count ||
            s->imaging.post_handler_event_pending > 1) return cp_record_fail(s, &r, CP_BAD);
        fields = cp_imaging_param_fields(param);
        param_revision = s->params.revision;
        param_writes = s->params.writes;
        param_command = s->params.last_command;
        for (i = 0; i < param->count; i++) {
            changes[i].before = s->params.value[fields[i].slot];
            changes[i].after = param_value(&fields[i], r.raw);
        }
    }
    if (previous_requests == (cp_u64)-1 || s->request_frees == (cp_u64)-1 ||
        s->rejected == (cp_u64)-1 || s->failures == (cp_u64)-1 ||
        s->caller_retained == (cp_u64)-1 || (target && target->revision == (cp_u64)-1) ||
        s->imaging.accepted == (cp_u64)-1 || s->imaging.handler_effects == (cp_u64)-1 ||
        s->imaging.readbacks > (cp_u64)-1 - 2 ||
        (dirty && s->imaging.dirty_revision == (cp_u64)-1) ||
        s->imaging.common_dirty > 1 || s->imaging.dirty_pending > 1 ||
        s->imaging.common_dirty != s->imaging.dirty_pending)
        return cp_record_fail(s, &r, CP_BAD);
    before = s->imaging;
    expected = before;
    if (policy) {
        expected.policy416f.enabled=r.raw[8]==1;expected.policy416f.enabled_known=1;
        if (r.raw[8]==1 || r.raw[9]==1) {
            expected.policy416f.mode=r.raw[9];expected.policy416f.mode_known=1;
        }
        expected.policy416f.revision++;
    } else if (area) {
        changed = before.block4022.af_area != r.raw[8] ||
            before.block4022.focus_area_semimulti_num != area_u16(r.raw + 18) ||
            before.block4022.spot_x != area_u16(r.raw + 10) ||
            before.block4022.spot_y != area_u16(r.raw + 12);
        clear = before.block4022.gate != 0 || changed ||
            before.block4022.frame_width != area_u16(r.raw + 28) ||
            before.block4022.frame_height != area_u16(r.raw + 30);
        if (clear) expected.block4022.clear_state = 0;
        if (changed) expected.block4022.change_counter = (unsigned char)(before.block4022.change_counter + 1u);
        area_fields(&expected.block4022, r.raw);
        expected.block4022.revision++;
        expected.block4022.post_handler_event_pending = 1;
    } else if (select) {
        cp_u32 old = before.block4022.state_804, now = r.raw[8];
        unsigned toggled = old != now && ((old == 0 && now == 1) || (old == 1 && now == 0));
        if (before.block4022.gate != 0 || old != now) expected.block4022.clear_state = 0;
        if (toggled) expected.block4022.change_counter =
            (unsigned char)(before.block4022.change_counter + 1u);
        expected.block4022.state_804 = now;
        expected.block4022.value_89c = r.raw[10];
        expected.block4022.revision++;
        expected.block4022.post_handler_event_pending = 1;
    } else if (callback) {
        static const cp_u32 descriptor[7] = {0xb43d8efu, 0, 0xb715a05u, 0, 0, 0, 0};
        /* Original descriptor fields are opaque data here, never invoked as host pointers. */
        memcpy(expected.callback.work, descriptor, sizeof(descriptor));
        expected.callback.work_bytes = sizeof(descriptor);
        expected.callback.queued = expected.callback.post_handler_event_pending = 1;
        expected.callback.submitted++;
    } else if (parameter_mode) {
        expected.parameter_mode.raw = 1;
        expected.parameter_mode.revision++;
    } else if (tracking) {
        static const unsigned char work[12] = {1, 9, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0};
        memcpy(expected.tracking.work, work, sizeof(work));
        expected.tracking.work_bytes = sizeof(work);
        expected.tracking.queued = 1;
        expected.tracking.submitted++;
        expected.tracking.post_handler_event_pending = 1;
    } else if (block) {
        for (i = 0; i < 6; i++) {
            expected.block401c.fields[i].raw = 0;
            expected.block401c.fields[i].known = 1;
            expected.block401c.fields[i].revision++;
        }
        memcpy(expected.block401c.raw, r.raw + 8, 16);
        expected.block401c.known = 1;
        expected.block401c.post_handler_event_pending = 1;
        expected.block401c.revision++;
    } else if (param) {
        expected.post_handler_event_pending = 1;
        /* Keep the three existing diagnostic word views of the same copies. */
        if (target) {
            next = r.command == 0x40b8 ? &expected.word40b8 :
                   r.command == 0x402a ? &expected.word402a : &expected.word40af;
            next->raw = changes[0].after;
            next->known = 1;
            next->revision++;
        }
    } else {
        next = r.command == 0x40b8 ? &expected.word40b8 :
               r.command == 0x402a ? &expected.word402a :
               r.command == 0x40af ? &expected.word40af :
               r.command == 0x409c ? &expected.direct_zoom :
               r.command == 0x40ed ? &expected.face_detection_override : &expected.word4043;
        next->known = 1;
        next->raw = direct_zoom ? (next->raw + 1) & 0xff : shift_reset ? 1 : r.command==0x40ed ? r.raw[8]!=0 : r.raw[8];
        if (r.command==0x40ed) expected.post_handler_event_pending=1;
        next->revision++;
    }
    if (dirty) {
        expected.common_dirty = 1; expected.dirty_pending = 1; expected.dirty_revision++;
    }
    expected.handler_effects++;
    expected.readbacks += 2;
    s->pending = 1;
    rc = metadata(o, c, body, bytes);
    if (!rc) rc = interrupted(s, o, c);
    if (!rc) rc = guard(s, a);
    if (!rc) rc = verify(s, &before);
    if (!rc) rc = param_verify(s, param, changes, 0, param_revision, param_writes, param_command);
    if (!rc && memcmp(body, r.raw, (unsigned)bytes)) rc = CP_BAD;
    if (!rc && tracking) rc = tracking_inventory(s, a, o, c);
    if (rc) goto done;
    if (policy) {
        s->imaging.policy416f.enabled=r.raw[8]==1;s->imaging.policy416f.enabled_known=1;
        if (r.raw[8]==1 || r.raw[9]==1) {
            s->imaging.policy416f.mode=r.raw[9];s->imaging.policy416f.mode_known=1;
        }
        s->imaging.policy416f.revision++;
    } else if (area) {
        if (clear) s->imaging.block4022.clear_state = 0;
        if (changed) s->imaging.block4022.change_counter = expected.block4022.change_counter;
        area_fields(&s->imaging.block4022, r.raw);
        s->imaging.block4022.revision++;
        /* Optional route-record/checker diagnostics and the RTOS event are not executed. */
        s->imaging.block4022.post_handler_event_pending = 1;
    } else if (select) {
        cp_u32 old = before.block4022.state_804, now = r.raw[8];
        unsigned toggled = old != now && ((old == 0 && now == 1) || (old == 1 && now == 0));
        if (before.block4022.gate != 0 || old != now) s->imaging.block4022.clear_state = 0;
        if (toggled) s->imaging.block4022.change_counter =
            (unsigned char)(before.block4022.change_counter + 1u);
        s->imaging.block4022.state_804 = now;
        s->imaging.block4022.value_89c = r.raw[10];
        s->imaging.block4022.revision++;
        s->imaging.block4022.post_handler_event_pending = 1;
    } else if (callback) {
        for (i = 0; i < sizeof(expected.callback.work); i++)
            ((volatile unsigned char *)s->imaging.callback.work)[i] = expected.callback.work[i];
        s->imaging.callback.work_bytes = sizeof(expected.callback.work);
        s->imaging.callback.queued = s->imaging.callback.post_handler_event_pending = 1;
        s->imaging.callback.submitted++;
    } else if (parameter_mode) {
        /* Real owned refresh; mode1 preserves the unrelated business fields. */
        s->imaging.parameter_mode.raw = 1;
        s->imaging.parameter_mode.revision++;
    } else if (tracking) {
        for (i = 0; i < sizeof(expected.tracking.work); i++)
            ((volatile unsigned char *)s->imaging.tracking.work)[i] = expected.tracking.work[i];
        s->imaging.tracking.work_bytes = sizeof(expected.tracking.work);
        s->imaging.tracking.queued = 1;
        s->imaging.tracking.submitted++;
        s->imaging.tracking.post_handler_event_pending = 1;
    } else if (block) {
        /* Signed delta zero is identity: preserve the entire opaque accumulator. */
        for (i = 0; i < 6; i++) {
            s->imaging.block401c.fields[i].raw = 0;
            s->imaging.block401c.fields[i].known = 1;
            s->imaging.block401c.fields[i].revision++;
        }
        memcpy(s->imaging.block401c.raw, r.raw + 8, 16);
        s->imaging.block401c.known = 1;
        s->imaging.block401c.post_handler_event_pending = 1;
        s->imaging.block401c.revision++;
    } else if (param) {
        for (i = 0; i < param->count; i++) s->params.value[fields[i].slot] = changes[i].after;
        s->params.revision++;
        s->params.writes += param->count;
        s->params.last_command = r.command;
        s->imaging.post_handler_event_pending = 1;
        if (target) { target->raw = changes[0].after; target->known = 1; target->revision++; }
    } else {
        target->raw = direct_zoom ? (target->raw + 1) & 0xff : shift_reset ? 1 : r.command==0x40ed ? r.raw[8]!=0 : r.raw[8];
        target->known = 1; target->revision++;
        if (r.command==0x40ed) s->imaging.post_handler_event_pending=1;
    }
    if (dirty) {
        s->imaging.common_dirty = 1;
        s->imaging.dirty_pending = 1;
        s->imaging.dirty_revision++;
    }
    s->imaging.handler_effects++;
    s->imaging.readbacks += 2;
    r.setter_rc = 0;
    rc = interrupted(s, o, c);
    if (!rc) rc = guard(s, a);
    if (!rc) rc = r.readback_rc = verify(s, &expected);
    if (!rc) rc = r.readback_rc = param_verify(s, param, changes, 1,
        param_revision + 1, param_writes + (param ? param->count : 0), r.command);
    if (!rc) rc = r.readback_rc = verify(s, &expected);
    if (!rc) rc = r.readback_rc = param_verify(s, param, changes, 1,
        param_revision + 1, param_writes + (param ? param->count : 0), r.command);
    if (!rc) rc = metadata(o, c, body, bytes);
    if (!rc) rc = interrupted(s, o, c);
    if (!rc) rc = guard(s, a);
    if (!rc) rc = verify(s, &expected);
    if (!rc && tracking) rc = tracking_inventory(s, a, o, c);
    if (!rc) rc = verify(s, &expected);
    if (!rc) rc = param_verify(s, param, changes, 1,
        param_revision + 1, param_writes + (param ? param->count : 0), r.command);
    if (!rc && memcmp(body, r.raw, (unsigned)bytes)) rc = CP_BAD;
    if (rc) goto done;
    r.request_owner = CP_OWNER_PROVIDER;
    rc = r.request_free_rc = o->release(c, qid, body);
    if (!rc) { r.request_owner = CP_OWNER_FREED; s->request_frees++; }
    else r.request_owner = CP_OWNER_UNCERTAIN;
    if (!rc) rc = interrupted(s, o, c);
    if (!rc) rc = guard(s, a);
    if (!rc) rc = verify(s, &expected);
    if (!rc) rc = param_verify(s, param, changes, 1,
        param_revision + 1, param_writes + (param ? param->count : 0), r.command);
    if (!rc) {
        s->imaging.accepted++;
        if (!s->owner_bound) { s->owner = *a; s->owner_bound = 1; }
    }
done:
    if (rc) {
        s->imaging = before;
        if (param) {
            for (i = 0; i < param->count; i++) s->params.value[fields[i].slot] = changes[i].before;
            s->params.revision = param_revision;
            s->params.writes = param_writes;
            s->params.last_command = param_command;
        }
        r.rollback_rc = verify(s, &before);
        if (!r.rollback_rc) r.rollback_rc = param_verify(s, param, changes, 0, param_revision, param_writes, param_command);
        if (!r.rollback_rc) r.rollback_rc = verify(s, &before);
        if (!r.rollback_rc) r.rollback_rc = param_verify(s, param, changes, 0, param_revision, param_writes, param_command);
        if (r.rollback_rc) { r.control_uncertain = 1; rc = r.rollback_rc; }
    }
    s->pending = 0;
    if (rc) return cp_record_fail(s, &r, rc);
    s->last = r;
    return 0;
}
