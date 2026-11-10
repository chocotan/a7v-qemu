/* SPDX-License-Identifier: GPL-2.0-only */
#include "core.h"

static const unsigned payload_sizes[MPS_PRIMARY_SLOTS] = {
    0, 0, 280, 320, 304, 8, 0, 8, 44, 12, 2, 4, 1, 16, 128
};
#define MPS_INITIALIZED 0x4d505331u
#define MPS_SCALARS ((1u << 10) | (1u << 11) | (1u << 12))
#define MPS_SPARSE_MODELS (MPS_SCALARS | (1u << 7))

static mps_u32 le32(const unsigned char *p)
{
    return (mps_u32)p[0] | (mps_u32)p[1] << 8 |
           (mps_u32)p[2] << 16 | (mps_u32)p[3] << 24;
}

unsigned mps_payload_size(unsigned model)
{
    return model < MPS_PRIMARY_SLOTS ? payload_sizes[model] : 0;
}

static int identity_valid(const struct mps_identity *id)
{
    return id && id->instance && id->generation && id->actor;
}

int mps_identity_equal(const struct mps_identity *a, const struct mps_identity *b)
{
    return identity_valid(a) && identity_valid(b) && a->instance == b->instance &&
           a->generation == b->generation && a->actor == b->actor;
}

static int owned(const struct mps_registry *r, const struct mps_identity *id)
{
    return r && r->initialized == MPS_INITIALIZED &&
           (r->profile == MPS_SOURCE_INVENTORY || r->profile == MPS_VIRTUAL_UI_SPARSE) &&
           mps_identity_equal(&r->identity, id);
}

int mps_initialize_profile(struct mps_registry *r, const struct mps_identity *id,
                            enum mps_inventory_profile profile)
{
    struct mps_identity copy;
    unsigned i;
    if (!r || r->initialized || !identity_valid(id) ||
        (profile != MPS_SOURCE_INVENTORY && profile != MPS_VIRTUAL_UI_SPARSE)) return MPS_BAD;
    copy = *id;
    memset(r, 0, sizeof(*r));
    r->identity = copy;
    r->revision = 1;
    r->control_state = MPS_UNKNOWN_STATE;
    r->profile = profile;
    for (i = 0; i < MPS_PRIMARY_SLOTS; ++i) {
        struct mps_value *v = &r->slots[i];
        /* No indirect registration address or ID0/1/6 call in the fixed CP census. */
        v->presence = payload_sizes[i] ? MPS_SLOT_PRESENT : MPS_SLOT_ABSENT;
        v->bytes = payload_sizes[i];
        if (profile == MPS_VIRTUAL_UI_SPARSE && payload_sizes[i] && !(MPS_SPARSE_MODELS & (1u << i))) {
            v->presence = MPS_SLOT_UNREGISTERED;
            v->bytes = 0;
        }
        if (MPS_SCALARS & (1u << i)) {
            /* Explicit CP b9131d6/b9136e8/b913c30 bzero, not raw BSS contents. */
            v->origin = MPS_SCALAR_CONSTRUCTOR;
            v->initialized = 1;
            v->revision = 1;
        }
    }
    r->initialized = MPS_INITIALIZED;
    return 0;
}

int mps_initialize(struct mps_registry *r, const struct mps_identity *id)
{
    return mps_initialize_profile(r, id, MPS_SOURCE_INVENTORY);
}

int mps_scalar_write(struct mps_registry *r, const struct mps_identity *id, unsigned model,
                     const void *payload, unsigned bytes)
{
    unsigned char copy[4];
    struct mps_value *v;
    if (!owned(r, id) || model >= MPS_PRIMARY_SLOTS || !(MPS_SCALARS & (1u << model)) ||
        !payload || bytes != payload_sizes[model] || r->revision == ~(mps_u64)0)
        return MPS_BAD;
    v = &r->slots[model];
    if (v->presence != MPS_SLOT_PRESENT || v->bytes != bytes ||
        !v->initialized || (v->origin != MPS_SCALAR_CONSTRUCTOR && v->origin != MPS_SCALAR_WRITE) ||
        v->revision == ~(mps_u64)0) return MPS_BAD;
    memcpy(copy, payload, bytes);
    memcpy(v->payload, copy, bytes);
    ++v->revision;
    ++r->revision;
    v->origin = MPS_SCALAR_WRITE;
    return memcmp(v->payload, copy, bytes) ? MPS_BAD : 0;
}

int mps_readback(const struct mps_registry *r, const struct mps_identity *id, unsigned model,
                 struct mps_value *out)
{
    if (!owned(r, id) || !out || model >= MPS_PRIMARY_SLOTS ||
        r->slots[model].presence != MPS_SLOT_PRESENT || !r->slots[model].initialized ||
        !r->slots[model].revision || r->slots[model].bytes != payload_sizes[model] ||
        (r->slots[model].origin == MPS_FUNCTIONAL_SOURCE ? !r->slots[model].resource :
         (!(MPS_SCALARS & (1u << model)) ||
          (r->slots[model].origin != MPS_SCALAR_CONSTRUCTOR && r->slots[model].origin != MPS_SCALAR_WRITE))))
        return MPS_BAD;
    *out = r->slots[model];
    return 0;
}

int mps_request_valid(mps_u32 qid, mps_u32 source, int sync,
                      const void *body, unsigned bytes)
{
    const unsigned char *p = body;
    return qid == MPS_QID && source == MPS_SOURCE && !sync && p && bytes == 8 &&
           le32(p) == 0 && le32(p + 4) == 8;
}

int mps_validate_records(const void *body, unsigned bytes, mps_u32 *mask)
{
    const unsigned char *p = body;
    unsigned at = 8, last = 0;
    mps_u32 found = 0;
    if (!p || !mask || bytes <= 8 || bytes > MPS_POOL_BYTES ||
        le32(p) != 1 || le32(p + 4) != bytes) return MPS_BAD;
    while (at < bytes) {
        unsigned id, size;
        if (bytes - at < 8) return MPS_BAD;
        id = le32(p + at);
        size = le32(p + at + 4);
        if (id >= MPS_PRIMARY_SLOTS || id <= last || !payload_sizes[id] ||
            size != payload_sizes[id] || size > bytes - at - 8) return MPS_BAD;
        found |= 1u << id;
        last = id;
        at += 8 + size;
    }
    if (!found) return MPS_BAD;
    *mask = found;
    return 0;
}

static int stop_at(struct mps_stop *stop, enum mps_reason reason)
{
    if (stop) stop->reason = reason;
    return MPS_BAD;
}

int mps_read_twice(const struct mps_identity *id, const struct mps_reader *reader,
                   struct mps_workspace *work, struct mps_stop *stop)
{
    if (stop) {
        memset(stop, 0, sizeof(*stop));
        stop->request_retained = 1;
    }
    if (!identity_valid(id) || !reader || !reader->read || !work || !stop)
        return stop_at(stop, MPS_STOP_ARGUMENT);
    if (reader->read(reader->context, &work->first) ||
        reader->read(reader->context, &work->second))
        return stop_at(stop, MPS_STOP_SOURCE_READ);
    if (!owned(&work->first, id) || !owned(&work->second, id))
        return stop_at(stop, MPS_STOP_OWNER);
    if (memcmp(&work->first, &work->second, sizeof(work->first)))
        return stop_at(stop, MPS_STOP_SOURCE_CHANGED);
    return 0;
}

static int data_admit(const struct mps_registry *r, const struct mps_identity *id,
                       struct mps_stop *stop)
{
    unsigned i, total = 8;
    if (!stop) return MPS_BAD;
    memset(stop, 0, sizeof(*stop));
    stop->request_retained = 1;
    stop->model = MPS_PRIMARY_SLOTS;
    if (!owned(r, id)) return stop_at(stop, MPS_STOP_OWNER);
    if (r->profile != MPS_SOURCE_INVENTORY && r->profile != MPS_VIRTUAL_UI_SPARSE)
        return stop_at(stop, MPS_STOP_INVENTORY);
    for (i = 0; i < MPS_PRIMARY_SLOTS; ++i) {
        const struct mps_value *v = &r->slots[i];
        unsigned expected = payload_sizes[i] ? MPS_SLOT_PRESENT : MPS_SLOT_ABSENT;
        unsigned size = payload_sizes[i];
        if (r->profile == MPS_VIRTUAL_UI_SPARSE && size && !(MPS_SPARSE_MODELS & (1u << i))) {
            expected = MPS_SLOT_UNREGISTERED;
            size = 0;
        }
        if (v->presence == MPS_SLOT_UNKNOWN) stop->unknown_slots |= 1u << i;
        else if (v->presence != expected || v->bytes != size)
            return stop_at(stop, MPS_STOP_INVENTORY);
        if (!size) continue;
        if (total > MPS_POOL_BYTES - 8 - size)
            return stop_at(stop, MPS_STOP_OVERFLOW);
        total += 8 + size;
        if (!v->initialized || !v->revision ||
            (v->origin == MPS_FUNCTIONAL_SOURCE ? !v->resource :
             (!(MPS_SCALARS & (1u << i)) ||
              (v->origin != MPS_SCALAR_CONSTRUCTOR && v->origin != MPS_SCALAR_WRITE)))) {
            stop->missing_payloads |= 1u << i;
            if (stop->model == MPS_PRIMARY_SLOTS) stop->model = i;
        }
    }
    stop->required_bytes = total;
    if (stop->unknown_slots) return stop_at(stop, MPS_STOP_INVENTORY);
    if (stop->missing_payloads) return stop_at(stop, MPS_STOP_PAYLOAD);
    return 0;
}

int mps_fullsync_admit(const struct mps_registry *r, const struct mps_identity *id,
                       struct mps_stop *stop)
{
    int rc = data_admit(r, id, stop);
    if (stop) stop->missing_control = 3;
    if (rc) return rc;
    /* CP7 must bind and execute the actual op3/control consumer, not a ready bool. */
    return stop_at(stop, MPS_STOP_CONTROL);
}

int mps_update_from_source(struct mps_registry *r, const struct mps_identity *id, unsigned model,
                           const struct mps_model_reader *reader, struct mps_model_workspace *work,
                           struct mps_stop *stop)
{
    const struct mps_model_source *source;
    struct mps_value *v;
    unsigned i;
    if (!stop) return MPS_BAD;
    memset(stop, 0, sizeof(*stop));
    stop->model = model;
    if (!owned(r, id)) return stop_at(stop, MPS_STOP_OWNER);
    if (!reader || !reader->read || !work || model >= MPS_PRIMARY_SLOTS ||
        !payload_sizes[model]) return stop_at(stop, MPS_STOP_ARGUMENT);
    v = &r->slots[model];
    if (v->presence != MPS_SLOT_PRESENT || v->bytes != payload_sizes[model])
        return stop_at(stop, MPS_STOP_INVENTORY);
    if (reader->read(reader->context, model, &work->first) ||
        reader->read(reader->context, model, &work->second))
        return stop_at(stop, MPS_STOP_SOURCE_READ);
    source = &work->first;
    if (!mps_identity_equal(id, &source->identity) ||
        !mps_identity_equal(id, &work->second.identity)) return stop_at(stop, MPS_STOP_OWNER);
    if (memcmp(source, &work->second, sizeof(*source)))
        return stop_at(stop, MPS_STOP_SOURCE_CHANGED);
    if (source->model != model || source->bytes != payload_sizes[model] ||
        !source->revision || !source->resource) return stop_at(stop, MPS_STOP_PAYLOAD);
    for (i = 0; i < MPS_MAX_PAYLOAD; ++i) {
        unsigned known = (source->known[i / 8] >> (i % 8)) & 1u;
        if (known != (i < source->bytes)) return stop_at(stop, MPS_STOP_PAYLOAD);
    }
    v = &r->slots[model];
    if (v->presence != MPS_SLOT_PRESENT || v->bytes != source->bytes)
        return stop_at(stop, MPS_STOP_INVENTORY);
    if (v->origin == MPS_FUNCTIONAL_SOURCE &&
        (v->resource != source->resource || source->revision <= v->revision))
        return stop_at(stop, MPS_STOP_SOURCE_CHANGED);
    if (r->revision == ~(mps_u64)0) return stop_at(stop, MPS_STOP_OVERFLOW);
    memcpy(v->payload, source->payload, source->bytes);
    v->revision = source->revision;
    v->resource = source->resource;
    v->origin = MPS_FUNCTIONAL_SOURCE;
    v->initialized = 1;
    ++r->revision;
    return 0;
}

static void put32(unsigned char *p, mps_u32 n)
{
    p[0] = (unsigned char)n; p[1] = (unsigned char)(n >> 8);
    p[2] = (unsigned char)(n >> 16); p[3] = (unsigned char)(n >> 24);
}

int mps_encode_snapshot(const struct mps_identity *id, const struct mps_reader *reader,
                         struct mps_workspace *work, void *output, unsigned capacity,
                         unsigned *written, struct mps_stop *stop)
{
    unsigned char *p = output;
    unsigned i, at = 8;
    if (!stop || !written) return MPS_BAD;
    memset(stop, 0, sizeof(*stop));
    *written = 0;
    if (!p || !work) return stop_at(stop, MPS_STOP_ARGUMENT);
    if (mps_read_twice(id, reader, work, stop)) return MPS_BAD;
    if (data_admit(&work->first, id, stop)) return MPS_BAD;
    if (capacity < stop->required_bytes) return stop_at(stop, MPS_STOP_OVERFLOW);
    /* Caller supplies an independent native allocation, never a source/workspace view. */
    {
        unsigned long start = (unsigned long)output, scratch = (unsigned long)work;
        if (start <= scratch ? scratch - start < stop->required_bytes :
            start - scratch < sizeof(*work)) return stop_at(stop, MPS_STOP_ARGUMENT);
    }
    put32(p, 1); put32(p + 4, stop->required_bytes);
    for (i = 0; i < MPS_PRIMARY_SLOTS; ++i) {
        const struct mps_value *v = &work->first.slots[i];
        if (v->presence != MPS_SLOT_PRESENT) continue;
        put32(p + at, i); put32(p + at + 4, v->bytes);
        memcpy(p + at + 8, v->payload, v->bytes);
        at += 8 + v->bytes;
    }
    *written = at;
    return 0;
}

int mps_receive(const struct mps_identity *id, mps_u32 qid, mps_u32 source, int sync,
                const void *body, unsigned bytes, const struct mps_reader *reader,
                struct mps_workspace *work, struct mps_stop *stop)
{
    if (!stop) return MPS_BAD;
    memset(stop, 0, sizeof(*stop));
    stop->request_retained = 1;
    if (!mps_request_valid(qid, source, sync, body, bytes))
        return stop_at(stop, MPS_STOP_FRAMING);
    if (mps_read_twice(id, reader, work, stop)) return MPS_BAD;
    return mps_fullsync_admit(&work->first, id, stop);
}
