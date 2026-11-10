/* SPDX-License-Identifier: GPL-2.0-only */
#include "core.h"

int cp_hdmi_profile_valid(const char *profile)
{
    return profile && (!strcmp(profile,CP_CAPID_ONLY) || !strcmp(profile,CP_HDMI_PROFILE));
}
static int object_valid(const struct cp_object *o,const struct cp_state *s,size_t bytes)
{
    return o->owner==s && o->generation==s->instance_generation && o->bytes==bytes;
}
int cp_hdmi_create(struct cp_state *s,const char *profile)
{
    struct cp_hdmi_model *m;
    if (!s || s->phase==CP_UNBOUND || !cp_hdmi_profile_valid(profile) || s->hdmi.enabled ||
        s->pending || s->requests || s->instance_generation) return CP_BAD;
    if (!strcmp(profile,CP_CAPID_ONLY)) return 0;
    m=&s->hdmi;
    /* One non-unloadable CP instance: owner address plus lifetime generation 1. */
    s->instance_generation=1;
    memset(m,0,sizeof(*m));
#define OWN(field) m->field.id=(struct cp_object){s,s->instance_generation,sizeof(m->field)}
    OWN(manager); OWN(current_state); OWN(shared); OWN(wrapper); OWN(parameter); OWN(adf); OWN(routes);
#undef OWN
    m->manager.current_state=&m->current_state; m->manager.shared=&m->shared;
    m->shared.wrapper=&m->wrapper; m->wrapper.parameter=&m->parameter;
    m->current_state.state=CP_CONNECTOR_DISCONNECTED;
    m->routes.source=CP_ROUTES_EXPLICIT_EMPTY_EXTERNAL_V1;
    m->routes.connector=CP_CONNECTOR_DISCONNECTED; m->routes.known=1;
    m->created=7; m->bound=4; m->enabled=1;
    return 0;
}
static int model_read(const struct cp_state *s,struct cp_hdmi_values *out)
{
    const struct cp_hdmi_model *m;
    const struct cp_route_inventory *r;
    if (!s || !out || !s->instance_generation) return CP_BAD;
    m=&s->hdmi; r=&m->routes;
    if (m->enabled!=1 || m->created!=7 || m->bound!=4) return CP_BAD;
#define VALID(field) if (!object_valid(&m->field.id,s,sizeof(m->field))) return CP_BAD
    VALID(manager); VALID(current_state); VALID(shared); VALID(wrapper); VALID(parameter); VALID(adf); VALID(routes);
#undef VALID
    /* Equality to owned ranges is checked before following any binding. */
    if (m->manager.current_state!=&m->current_state || m->manager.shared!=&m->shared ||
        m->shared.wrapper!=&m->wrapper || m->wrapper.parameter!=&m->parameter ||
        m->manager.current_state->state!=CP_CONNECTOR_DISCONNECTED) return CP_BAD;
    if (r->known!=1 || r->source!=CP_ROUTES_EXPLICIT_EMPTY_EXTERNAL_V1 ||
        r->connector==CP_CONNECTOR_UNKNOWN || r->count>r->capacity || r->entries || r->capacity) return CP_BAD;
    out->active=(r->count!=0 || r->connector!=CP_CONNECTOR_DISCONNECTED);
    /* b0ba636(default): admit only a proven inactive route, no changed mask or notification. */
    if (out->active || r->guard244 || r->guard246 || r->mask || r->aggregate || r->notifications ||
        r->cached[0] || r->cached[1] || r->cached[2]) return CP_BAD;
    out->raw=m->manager.shared->raw_premium;
    out->selector=m->manager.shared->wrapper->parameter->premium_selector;
    out->format=m->adf.format;
    out->tc_output=m->manager.shared->wrapper->parameter->tc_output;
    out->tc_known=m->manager.shared->wrapper->parameter->tc_known;
    return 0;
}
int cp_hdmi_readback(const struct cp_state *s,struct cp_hdmi_values *out)
{
    int rc=model_read(s,out);
    if (rc) return rc;
    if (out->selector!=(out->raw==1 ? 1u : out->raw==2 ? 2u : 0u) || out->format>1 ||
        out->tc_known>1 || (out->tc_known && out->tc_output>1)) return CP_BAD;
    return 0;
}
int cp_hdmi_set_premium(struct cp_state *s,unsigned char raw)
{
    struct cp_hdmi_values v;
    cp_u32 normalized=raw==1 ? 1u : raw==2 ? 2u : 0u;
    int rc=cp_hdmi_readback(s,&v);
    if (rc) return rc;
    s->hdmi.manager.shared->raw_premium=raw;
    s->hdmi.manager.shared->wrapper->parameter->premium_selector=normalized;
    s->hdmi.premium_writes++;
    rc=cp_hdmi_readback(s,&v);
    if (!rc && (v.raw!=raw || v.selector!=normalized)) rc=CP_BAD;
    if (!rc) s->hdmi.premium_readbacks++;
    return rc;
}
int cp_hdmi_set_format(struct cp_state *s,cp_u32 format)
{
    struct cp_hdmi_values v;
    int rc=cp_hdmi_readback(s,&v);
    if (rc || format>1) return rc ? rc : CP_BAD;
    s->hdmi.adf.format=format; s->hdmi.format_writes++;
    rc=cp_hdmi_readback(s,&v);
    if (!rc && v.format!=format) rc=CP_BAD;
    if (!rc) s->hdmi.format_readbacks++;
    return rc;
}
int cp_hdmi_set_tc_output(struct cp_state *s,cp_u32 wire)
{
    struct cp_hdmi_values v;
    int rc=cp_hdmi_readback(s,&v);
    if (rc || wire>1) return rc ? rc : CP_BAD;
    /* Unknown raw preimages are opaque; selector10 stores the whole wire u32. */
    s->hdmi.manager.shared->wrapper->parameter->tc_output=wire;
    s->hdmi.manager.shared->wrapper->parameter->tc_known=1;
    s->hdmi.tc_output_writes++;
    rc=cp_hdmi_readback(s,&v);
    if (!rc && (v.tc_known!=1 || v.tc_output!=wire)) rc=CP_BAD;
    if (!rc) s->hdmi.tc_output_readbacks++;
    return rc;
}
int cp_hdmi_restore(struct cp_state *s,const struct cp_hdmi_values *before)
{
    struct cp_hdmi_values after;
    int rc=model_read(s,&after);
    if (rc) return rc;
    s->hdmi.shared.raw_premium=(unsigned char)before->raw;
    s->hdmi.parameter.premium_selector=before->selector;
    s->hdmi.adf.format=before->format;
    s->hdmi.parameter.tc_output=before->tc_output;
    s->hdmi.parameter.tc_known=before->tc_known;
    rc=cp_hdmi_readback(s,&after);
    if (!rc && memcmp(before,&after,sizeof(after))) rc=CP_BAD;
    if (!rc) s->hdmi.rollbacks++;
    return rc;
}

int cp_hdmi_set_generic(struct cp_state *s, cp_u32 command, cp_u32 value)
{
    unsigned i;
    if (!s || !s->hdmi.enabled || !s->hdmi.bound) return CP_BAD;
    for (i = 0; i < s->hdmi.generic_count; i++)
        if (s->hdmi.generic[i].command == command) {
            s->hdmi.generic[i].value = value;
            s->hdmi.generic_writes++;
            return 0;
        }
    if (s->hdmi.generic_count >= CP_HDMI_GENERIC_MAX) return CP_BAD;
    s->hdmi.generic[s->hdmi.generic_count].command = command;
    s->hdmi.generic[s->hdmi.generic_count].value = value;
    s->hdmi.generic_count++;
    s->hdmi.generic_writes++;
    return 0;
}

int cp_hdmi_get_generic(const struct cp_state *s, cp_u32 command, cp_u32 *out)
{
    unsigned i;
    if (!s || !out) return CP_BAD;
    for (i = 0; i < s->hdmi.generic_count; i++)
        if (s->hdmi.generic[i].command == command) { *out = s->hdmi.generic[i].value; return 0; }
    return CP_BAD;
}
