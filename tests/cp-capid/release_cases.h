/* SPDX-License-Identifier: GPL-2.0-only */
#include "mp_state.h"
/* Included by test_service.c; uses its actual stream2 claim and owned message pool. */
struct release_fixture {
    struct fixture f;
    struct cp_ops transport;
    struct cp_mp_state *mp;
    void *input;
    unsigned infos, interrupts, release_queues;
    unsigned info_at, interrupt_at, reenter_at, read_at, selector_case;
    int info_fault, alloc_fault, send_action, late, queue_fault, queue_error, read_action;
};
static void *release_request(struct release_fixture *t, cp_u32 cookie)
{
    unsigned char *p = message(&t->f, CP_RELEASE_QID, 16, CP_RELEASE_SOURCE);
    p[0] = 5; p16(p + 2, 0x403d); p32(p + 4, cookie); p32(p + 8, 0x8000); p[12] = 1;
    return p;
}
static int release_call(struct release_fixture *t, void *p)
{
    t->input = p;
    return cp_dispatch(&t->f.state, &t->f.actor, 0, CP_RELEASE_QID,
        word((unsigned char *)p - 12), p, (int)word((unsigned char *)p - 8), &t->transport, t);
}
static void release_nested(struct release_fixture *t)
{
    void *p = release_request(t, 0x55);
    t->f.nested_request = p;
    CHECK(cp_dispatch(&t->f.state, &t->f.actor, 0, CP_RELEASE_QID,
        CP_RELEASE_SOURCE, p, 16, &t->transport, t) == CP_BUSY);
    CHECK(t->f.state.pending && packet(&t->f, p)->alive);
    CHECK(t->f.state.first_failure.request_pointer == (cp_u64)(unsigned long)p);
}
static int release_info(void *c, void *body, cp_u32 *source, int *bytes)
{
    struct release_fixture *t = c;
    struct packet *p = packet(&t->f, body);
    t->infos++;
    CHECK(p->alive && !p->queued && ((unsigned char *)body)[-14] == 1);
    *source = word((unsigned char *)body - 12); *bytes = (int)word((unsigned char *)body - 8);
    if (t->info_at == t->infos) switch (t->info_fault) {
    case 1: return -91;
    case 2: (*source)++; break;
    case 3: (*bytes)--; break;
    case 4: ((unsigned char *)t->input)[13] ^= 1; break;
    case 5: t->f.actor.self_exec_id++; break;
    }
    return 0;
}
static int release_interrupt(void *c)
{
    struct release_fixture *t = c;
    t->interrupts++;
    if (t->reenter_at == t->interrupts) release_nested(t);
    if (t->interrupt_at == t->interrupts) return -92;
    return t->late ? t->late : (int)t->f.state.quarantined;
}
static int release_allocate(void *c, cp_u32 qid, void **out, unsigned bytes)
{
    struct release_fixture *t = c;
    if (qid == MPC_QID || qid == MPS_DESTINATION || qid == CP_MP_UPDATE_DESTINATION) {
        CHECK((qid == MPC_QID && bytes == 4) || (qid == MPS_DESTINATION && bytes == CP_MP_BYTES) ||
              (qid == CP_MP_UPDATE_DESTINATION && bytes >= 12 && bytes <= 636));
        *out = message(&t->f, qid, bytes, 0); t->f.allocations++; return 0;
    }
    if (t->alloc_fault) {
        t->f.allocations++;
        switch (t->alloc_fault) {
        case 1: *out = t->input; break;
        case 2: *out = &t->f.state.release; break;
        case 3: *out = t->mp; break;
        case 4: *out = message(&t->f, qid, bytes, 0); break;
        case 5: *out = message(&t->f, qid, 8, 0); break;
        }
        return t->alloc_fault == 4 ? -94 : 0;
    }
    return allocate(c, qid, out, bytes);
}
static int release_queue(void *c, cp_u32 qid, struct cp_queue *out)
{
    struct release_fixture *t = c;
    CHECK(qid == CP_RELEASE_SOURCE || qid == MPS_DESTINATION);
    CHECK(!t->f.enqueued); memset(out, 0, sizeof(*out)); t->f.queue_checks++;
    if (qid == MPS_DESTINATION) { out->async_callbacks = 1; return 0; }
    t->release_queues++;
    if (t->queue_fault) {
        switch (t->queue_fault) {
        case 1: out->queued = 1; break;
        case 2: out->async_callbacks = 1; break;
        case 3: out->broadcast = 1; break;
        case 4: out->sync_callback = 1; break;
        case 5: *out = (struct cp_queue){17,18,19,20}; break;
        case 6: out->async_callbacks = 2; break;
        case 7: out->queued = out->async_callbacks = 1; break;
        case 8: out->queued = 0xffffffffu; break;
        case 9: out->async_callbacks = 0xffffffffu; break;
        case 10: out->queued = 1; out->async_callbacks = 2; break;
        }
    }
    return t->queue_error;
}
static int release_enqueue(void *c, cp_u32 qid, void *body)
{
    struct release_fixture *t = c;
    int rc = enqueue(c, qid, body);
    if (qid == CP_RELEASE_SOURCE && !rc) {
        if (t->send_action == 1) t->late = -96;
        if (t->send_action == 2) release_nested(t);
        if (t->send_action == 3) t->f.state.release.requested ^= 1;
    }
    return rc;
}
static int release_retire(void *c, cp_u32 qid, void *body)
{
    struct release_fixture *t = c;
    int rc = release(c, qid, body);
    if (qid == CP_RELEASE_QID && t->send_action == 4) release_nested(t);
    if (qid == CP_RELEASE_QID && t->send_action == 5) t->late = -97;
    return rc;
}
static int release_read(void *c, cp_u64 at, void *out, size_t bytes)
{
    struct release_fixture *t = c;
    int rc = mem_read(c, at, out, bytes);
    if (t->f.reads == t->read_at) {
        if (t->read_action == 1) t->f.alias[t->f.offset + CP_TABLE_BYTES - 1] = 1;
        if (t->read_action == 2) t->mp->no_frame.held_buffers = 1;
        if (t->read_action == 3) release_nested(t);
    }
    return rc;
}
static struct release_fixture *release_init(int enabled, int staged)
{
    struct release_fixture *t = calloc(1, sizeof(*t)); CHECK(t);
    init(&t->f); hdmi_enable(&t->f); audio_enable(&t->f);
    CHECK(!cp_display_bind(&t->f.state, CP_DISPLAY_PROFILE));
    CHECK(!cp_imaging_bind(&t->f.state, CP_IMAGING_PROFILE));
    CHECK(!cp_cec_create(&t->f.state, CP_CEC_PROFILE, 0));
    t->mp = calloc(1, sizeof(*t->mp)); CHECK(t->mp);
    t->transport = ops; t->transport.message_info = release_info;
    t->transport.interrupted = release_interrupt; t->transport.allocate = release_allocate;
    t->transport.queue = release_queue; t->transport.send = release_enqueue;
    t->transport.release = release_retire; t->transport.read = release_read;
    CHECK(!cp_mp_create(&t->f.state, t->mp, MPS_SPARSE_PROFILE, 0, &t->transport, t));
    cp_u64 generation = t->f.state.instance_generation;
    CHECK(!cp_release_create(&t->f.state, enabled ? CP_RELEASE_PROFILE : CP_RELEASE_DISABLED));
    CHECK(t->f.state.instance_generation == generation && !t->mp->bound);
    if (staged) {
        stage(&t->f, 4);
        void *p = message(&t->f, MPS_QID, 8, MPS_SOURCE); p32((unsigned char *)p + 4, 8);
        CHECK(!cp_mp_dispatch(&t->f.state, &t->f.actor, 0, MPS_QID, MPS_SOURCE, p, 8, &t->transport, t));
        struct packet *m = packet(&t->f, t->f.enqueued);
        CHECK(m->qid == MPS_DESTINATION && m->bytes == CP_MP_BYTES && word(m->body) == 1);
        CHECK(word((unsigned char *)m->body + 8) == 7 && word((unsigned char *)m->body + 12) == 8);
        CHECK(!memcmp((unsigned char *)m->body + 16, "\xff\xff\xff\xff\0\0\0\0", 8));
        m->queued = 0; t->f.enqueued = NULL; CHECK(!release(&t->f, m->qid, m->body));
        t->f.receiver_frees++;
        CHECK(t->mp->bound && t->mp->control.current_state == MPC_WAIT_FINAL_SCREEN);
    }
    t->f.reads = t->f.writes = t->f.queue_checks = t->f.allocations = t->f.sends = t->f.frees = 0;
    t->f.receiver_frees = t->f.publishes = t->infos = t->interrupts = 0;
    return t;
}
static void release_done(struct release_fixture *t)
{ done(&t->f); free(t->mp); free(t); }
static void release_receiver(struct release_fixture *t, cp_u32 cookie)
{
    unsigned char raw[12] = {1,0,0x3d,0x40,0,0,0,0,0,0xf0,0,0};
    p32(raw + 4, cookie);
    struct packet *p = packet(&t->f, t->f.enqueued);
    CHECK(p->qid == CP_RELEASE_SOURCE && p->queued && p->bytes == 12);
    CHECK(word((unsigned char *)p->body - 12) == CP_RELEASE_QID && !memcmp(p->body, raw, 12));
    CHECK(t->f.state.last.reply_owner == CP_OWNER_AP_QUEUE && t->f.state.last.published);
    p->queued = 0; t->f.enqueued = NULL; CHECK(!release(&t->f, p->qid, p->body));
    t->f.receiver_frees++;
}
static void release_success(void)
{
    static const cp_u32 cookies[] = {0x80000002u, 0, 0xffffffffu, 0x12345678u};
    struct release_fixture *t = release_init(1, 1);
    struct cp_state *before = malloc(sizeof(*before)); CHECK(before); *before = t->f.state;
    struct cp_mp_state *mp_before = malloc(sizeof(*mp_before)); CHECK(mp_before); *mp_before = *t->mp;
    unsigned char *table = malloc(CP_TABLE_BYTES); CHECK(table);
    memcpy(table, t->f.alias + t->f.offset, CP_TABLE_BYTES);
    CHECK(t->f.state.release.initial_writes == 1 && t->f.state.release.initial_readbacks == 1);
    CHECK(!t->f.state.release.hold_known && !t->f.state.release.other_known);
    for (unsigned i = 0; i < sizeof(cookies) / sizeof(cookies[0]); ++i) {
        CHECK(!release_call(t, release_request(t, cookies[i])));
        struct cp_release_state *r = &t->f.state.release;
        CHECK(r->requested == 0x8000 && !r->suppressed && r->effective == 0x8000);
        CHECK(r->arbiter_pending && r->maintenance_pending && !r->resource_completed);
        CHECK(r->accepted == i + 1 && r->reply_enqueued == i + 1 && r->request_retired == i + 1);
        CHECK(r->inventory_checks == 2 * (i + 1) && r->no_frame_reads == 4 * (i + 1));
        CHECK(r->table_bytes_checked == 0x10000u * (i + 1));
        CHECK(t->f.state.last.command == 0x403d && t->f.state.last.raw_bytes == 16);
        CHECK(t->f.state.last.request_owner == CP_OWNER_FREED && t->f.state.last.request_free_rc == 0);
        CHECK(t->f.state.last.release_cookie == cookies[i] && t->f.state.last.release_effective == 0x8000);
        release_receiver(t, cookies[i]); CHECK(t->f.receiver_frees == i + 1);
    }
    CHECK(!memcmp(table, t->f.alias + t->f.offset, CP_TABLE_BYTES));
    CHECK(!memcmp(&before->hdmi, &t->f.state.hdmi, sizeof(before->hdmi)));
    CHECK(!memcmp(&before->audio, &t->f.state.audio, sizeof(before->audio)));
    CHECK(!memcmp(&before->imaging, &t->f.state.imaging, sizeof(before->imaging)));
    CHECK(!memcmp(&before->cec, &t->f.state.cec, sizeof(before->cec)));
    CHECK(!memcmp(&before->lease, &t->f.state.lease, sizeof(before->lease)));
    /* MP scratch is consumed by inventory; business state and snapshots remain unchanged. */
    mp_before->work = t->mp->work; mp_before->model_work = t->mp->model_work;
    CHECK(!memcmp(mp_before, t->mp, sizeof(*mp_before)));
    CHECK(!t->f.writes && !t->f.publishes && t->f.state.phase == CP_ENABLED);
    free(table); free(mp_before); free(before); release_done(t);
}
static void release_rejected(struct release_fixture *t, void *body, int expected)
{
    struct cp_release_state before = t->f.state.release;
    struct cp_state *business = malloc(sizeof(*business)); CHECK(business); *business = t->f.state;
    unsigned char input[16]; memcpy(input, body, 16);
    int rc = release_call(t, body);
    if (!rc || (expected && rc != expected))
        fprintf(stderr, "release reject expected=%d actual=%d reads=%u infos=%u interrupts=%u info_at=%u read_action=%d\n",
            expected, rc, t->f.reads, t->infos, t->interrupts, t->info_at, t->read_action);
    CHECK(rc && (!expected || rc == expected));
    CHECK(t->f.state.quarantined && !t->f.state.pending && !t->f.state.last.published);
    CHECK(t->f.state.last.request_owner == CP_OWNER_CALLER && packet(&t->f, body)->alive);
    CHECK(!memcmp(input, body, 16) || t->info_fault == 4);
    CHECK(!memcmp(&before, &t->f.state.release, sizeof(before)));
    CHECK(!memcmp(&business->hdmi, &t->f.state.hdmi, sizeof(business->hdmi)));
    CHECK(!memcmp(&business->audio, &t->f.state.audio, sizeof(business->audio)));
    CHECK(!memcmp(&business->imaging, &t->f.state.imaging, sizeof(business->imaging)));
    CHECK(!memcmp(&business->cec, &t->f.state.cec, sizeof(business->cec)));
    CHECK(!t->f.writes && !t->f.publishes);
    free(business);
}
static void release_profiles(void)
{
    CHECK(cp_release_parameters_valid(CP_RELEASE_DISABLED) && cp_release_parameters_valid(CP_RELEASE_PROFILE));
    CHECK(!cp_release_parameters_valid(NULL) && !cp_release_parameters_valid("virtual-ui-release-lock"));
    CHECK(cp_release_create(NULL, CP_RELEASE_PROFILE) == CP_BAD);
    struct release_fixture *t = release_init(0, 0);
    CHECK(!cp_endpoint_supported(&t->f.state, CP_RELEASE_QID));
    CHECK(cp_release_create(&t->f.state, NULL) == CP_BAD);
    CHECK(!t->f.state.release.enabled && !t->mp->bound && !t->mp->no_frame.initialized);
    CHECK(!cp_release_create(&t->f.state, CP_RELEASE_PROFILE));
    CHECK(cp_release_create(&t->f.state, CP_RELEASE_PROFILE) == CP_BAD);
    CHECK(cp_release_create(&t->f.state, CP_RELEASE_DISABLED) == CP_BAD);
    CHECK(cp_endpoint_supported(&t->f.state, CP_RELEASE_QID)); release_done(t);
    t = release_init(0, 1);
    CHECK(release_call(t, release_request(t, 0x80000002u)) == CP_BAD && !t->f.state.quarantined);
    CHECK(!t->f.allocations && !t->infos && !t->f.reads);
    CHECK(cp_release_create(&t->f.state, CP_RELEASE_PROFILE) == CP_BAD); release_done(t);
    for (unsigned n = 0; n < 8; ++n) {
        t = release_init(0, 0);
        switch (n) {
        case 0: t->f.state.mp = NULL; break;
        case 1: t->mp->enabled = 0; break;
        case 2: t->mp->parent = NULL; break;
        case 3: t->mp->lease.generation++; break;
        case 4: t->f.state.phase = CP_ENABLED; break;
        case 5: t->f.state.requests = 1; break;
        case 6: t->mp->bound = 1; break;
        case 7: t->mp->quarantined = 1; break;
        }
        CHECK(cp_release_create(&t->f.state, CP_RELEASE_PROFILE) == CP_BAD);
        CHECK(!t->f.state.release.initialized); release_done(t);
    }
}
static void release_invalid(void)
{
    for (unsigned n = 0; n < 66; ++n) {
        struct release_fixture *t = release_init(1, 1);
        unsigned char *body = release_request(t, 0x80000002u);
        struct cp_release_state *r = &t->f.state.release;
        switch (n) {
        case 0: t->f.state.phase = CP_HEADER_SYNCED; break;
        case 1: t->f.state.lease_published = 0; break;
        case 2: t->f.state.producers = 1; break;
        case 3: t->f.state.borrowers = 1; break;
        case 4: t->f.actor.tgid++; break;
        case 5: t->f.actor.self_exec_id++; break;
        case 6: t->f.actor.mm_cookie++; break;
        case 7: t->f.state.owner_bound = 0; break;
        case 8: t->f.state.instance_generation++; break;
        case 9: t->f.state.lease.generation++; break;
        case 10: r->owner = NULL; break;
        case 11: r->lease_generation++; break;
        case 12: r->requested_known = 0; break;
        case 13: r->suppressed_known = 0; break;
        case 14: r->deferred_known = 0; break;
        case 15: r->deferred_outstanding = 0x100; break;
        case 16: r->cookie_tag_known = 0; break;
        case 17: r->cookie_tag = 0x55; break;
        case 18: r->resource_completed = 1; break;
        case 19: r->effective = 1; break;
        case 20: t->mp->no_frame.available_frames = 1; break;
        case 21: t->mp->no_frame.held_buffers = 1; break;
        case 22: t->mp->no_frame.identity.instance++; break;
        case 23: t->mp->no_frame.resource++; break;
        case 24: t->mp->no_frame.revision++; break;
        case 25: t->mp->no_frame.initialized = 0; break;
        case 26: t->mp->registry.slots[7].payload[0] ^= 1; break;
        case 27: t->mp->registry.slots[7].origin = MPS_OPAQUE; break;
        case 28: t->mp->registry.slots[7].resource++; break;
        case 29: t->mp->registry.profile = MPS_SOURCE_INVENTORY; break;
        case 30: t->mp->registry.slots[8].presence = MPS_SLOT_UNKNOWN; break;
        case 31: t->mp->registry.slots[8].presence = MPS_SLOT_PRESENT; break;
        case 32: t->mp->registry.slots[0].presence = MPS_SLOT_UNKNOWN; break;
        case 33: t->mp->control.pending_actions = 1; break;
        case 34: t->mp->control.reserved = 1; break;
        case 35: t->mp->control.initialized = 0; break;
        case 36: t->mp->control.owner.actor++; break;
        case 37: t->mp->identity.instance++; break;
        case 38: t->mp->lease.generation++; break;
        case 39: r->arbiter_pending = 2; break;
        case 40: t->mp->pending = 1; break;
        case 41: t->mp->quarantined = 1; break;
        case 42: t->mp->parent = NULL; break;
        case 43: t->mp->actor.self_exec_id++; break;
        case 44: p32(body - 12, CP_RELEASE_SOURCE + 1); break;
        case 45: p32(body - 8, 15); break;
        case 46: p32(body - 8, 17); break;
        case 47: body[0] = 1; break;
        case 48: body[1] = 1; break;
        case 49: body[2]++; break;
        case 50: p32(body + 8, 0x2000); break;
        case 51: p32(body + 8, 0x18000); break;
        case 52: body[12] = 0xff; break;
        case 53: body[12] = 2; break;
        case 54: body[13] = 1; break;
        case 55: body[14] = 1; break;
        case 56: body[15] = 1; break;
        case 57: t->transport.read = NULL; break;
        case 58: t->transport.message_info = NULL; break;
        case 59: t->f.audio_identity_fault = 11; break;
        case 60: t->mp->registry.identity.actor++; break;
        case 61: t->mp->registry.slots[10].initialized = 0; break;
        case 62: t->mp->control_owner.actor++; break;
        case 63: t->f.state.release.accepted = (cp_u64)-1; break;
        case 64: t->f.state.release.inventory_checks = (cp_u64)-1; break;
        case 65: t->f.alias[t->f.offset] ^= 1; break;
        }
        release_rejected(t, body, 0); CHECK(!t->f.sends); release_done(t);
    }
    struct release_fixture *t = release_init(1, 1);
    void *p = release_request(t, 0x80000002u);
    CHECK(cp_dispatch(&t->f.state, &t->f.actor, 1, CP_RELEASE_QID, CP_RELEASE_SOURCE,
        p, 16, &t->transport, t) == CP_BAD && packet(&t->f, p)->alive);
    CHECK(t->f.state.synchronous_rejected == 1); release_done(t);
}
static void release_table_cases(void)
{
    /* Each chunk boundary and the final record byte exercise the entire scan span. */
    for (unsigned n = 0; n < 66; ++n) {
        struct release_fixture *t = release_init(1, 1);
        size_t at = n < 64 ? 20 + n * 256 : n == 64 ? 21 : CP_TABLE_BYTES - 1;
        t->f.alias[t->f.offset + at] = 0x80;
        release_rejected(t, release_request(t, 0x80000002u), CP_BAD);
        CHECK(!t->f.sends && !t->f.allocations); release_done(t);
    }
    static const unsigned positions[] = {1,2,65,66,67,130,131,132,195,196,260};
    for (unsigned n = 0; n < sizeof(positions) / sizeof(positions[0]); ++n) {
        for (unsigned corrupt = 0; corrupt < 2; ++corrupt) {
            struct release_fixture *t = release_init(1, 1);
            if (corrupt) t->f.corrupt_read = (int)positions[n];
            else t->f.fail_read = (int)positions[n];
            release_rejected(t, release_request(t, 0x80000002u), corrupt ? CP_BAD : -71);
            CHECK(!t->f.sends); release_done(t);
        }
    }
    for (unsigned kind = 1; kind <= 3; ++kind) {
        struct release_fixture *t = release_init(1, 1);
        t->read_at = kind == 1 ? 65 : 260; t->read_action = (int)kind;
        release_rejected(t, release_request(t, 0x80000002u), 0);
        CHECK(!t->f.sends); release_done(t);
    }
}
static void release_queue_shapes(void)
{
    static const unsigned kinds[] = {0, 1, 2, 8};
    static const struct cp_queue shapes[] = {{0,0,0,0}, {1,0,0,0}, {0,1,0,0}, {0xffffffffu,0,0,0}};
    for (unsigned n = 0; n < sizeof(kinds) / sizeof(kinds[0]); ++n) {
        struct release_fixture *t = release_init(1, 1);
        t->queue_fault = (int)kinds[n];
        CHECK(!release_call(t, release_request(t, 0x80000002u)));
        CHECK(t->release_queues == 2 && t->f.state.last.release_queue_native_rc == 0);
        CHECK(t->f.state.last.queue_rc == 0 && !memcmp(&t->f.state.last.queue, &shapes[n], sizeof(shapes[n])));
        release_receiver(t, 0x80000002u); release_done(t);
    }
}
static void release_failures(void)
{
    for (unsigned n = 0; n < 30; ++n) {
        struct release_fixture *t = release_init(1, 1);
        switch (n) {
        case 0: t->f.fail_allocate = 1; break;
        case 1: t->f.null_allocate = 1; break;
        case 2: t->f.fail_send = 1; break;
        case 3: t->f.fail_send = t->f.fail_reply_free = 1; break;
        case 4: case 5: case 6: case 7: case 8: t->alloc_fault = (int)n - 3; break;
        case 9: case 10: case 11: case 12: t->queue_fault = (int)n - 6; break;
        case 13: t->queue_fault = 5; t->queue_error = -93; break;
        case 14: case 15: case 16: case 17: case 18:
            t->info_at = 1; t->info_fault = (int)n - 13; break;
        case 19: case 20: case 21: case 22: case 23:
            t->interrupt_at = n - 18; break;
        case 24: t->info_at = 5; t->info_fault = 2; break;
        case 25: t->info_at = 8; t->info_fault = 3; break;
        case 26: t->info_at = 8; t->info_fault = 4; break;
        case 27: t->queue_fault = 7; break;
        case 28: t->queue_fault = 9; break;
        case 29: t->queue_fault = 10; break;
        }
        void *body = release_request(t, 0x80000002u);
        release_rejected(t, body, 0);
        struct cp_record *r = &t->f.state.last;
        CHECK(!t->f.enqueued && r->request_pointer == (cp_u64)(unsigned long)body);
        if (n == 3) CHECK(r->reply_owner == CP_OWNER_UNCERTAIN && r->reply_free_rc == -77);
        if (n >= 4 && n <= 8) CHECK(r->reply_owner == CP_OWNER_UNCERTAIN);
        if ((n >= 9 && n <= 12) || n >= 27)
            CHECK(r->queue_rc == CP_BUSY && r->release_queue_native_rc == 0);
        if (n == 13) CHECK(r->queue_rc == -93 && r->release_queue_native_rc == -93 &&
            !memcmp(&r->queue, &(struct cp_queue){17,18,19,20}, sizeof(r->queue)));
        struct cp_record first = t->f.state.first_failure;
        CHECK(release_call(t, release_request(t, 0x77)) == CP_QUARANTINED);
        CHECK(!memcmp(&first, &t->f.state.first_failure, sizeof(first))); release_done(t);
    }
    for (unsigned n = 1; n <= 5; ++n) {
        struct release_fixture *t = release_init(1, 1); t->reenter_at = n;
        void *body = release_request(t, 0x80000002u);
        release_rejected(t, body, CP_QUARANTINED);
        CHECK(t->f.state.last.request_pointer == (cp_u64)(unsigned long)body);
        CHECK(t->f.state.first_failure.request_pointer == (cp_u64)(unsigned long)t->f.nested_request);
        release_done(t);
    }
    for (unsigned n = 0; n < 6; ++n) {
        struct release_fixture *t = release_init(1, 1);
        void *body = release_request(t, 0x80000002u);
        if (!n) t->f.fail_request_free = 1;
        else t->send_action = (int)n;
        CHECK(release_call(t, body) && t->f.state.quarantined && !t->f.state.pending);
        struct cp_record *r = &t->f.state.last;
        CHECK(r->published && r->reply_owner == CP_OWNER_AP_QUEUE && r->control_uncertain);
        CHECK(r->request_owner == (n ? CP_OWNER_FREED : CP_OWNER_UNCERTAIN));
        CHECK(t->f.state.release.accepted == 1 && t->f.state.release.reply_enqueued == 1);
        CHECK(t->f.state.release.request_retired == (n ? 1u : 0u));
        CHECK(t->f.state.release.arbiter_pending && t->f.state.release.maintenance_pending);
        CHECK(!t->f.state.release.resource_completed && r->request_pointer == (cp_u64)(unsigned long)body);
        release_receiver(t, 0x80000002u); CHECK(t->f.receiver_frees == 1); release_done(t);
    }
}
static void release_copies_and_fork(void)
{
    struct release_fixture *t = release_init(1, 1);
    struct cp_state *copy = malloc(sizeof(*copy)); CHECK(copy); *copy = t->f.state;
    void *body = release_request(t, 0x80000002u);
    CHECK(cp_dispatch(copy, &t->f.actor, 0, CP_RELEASE_QID, CP_RELEASE_SOURCE, body, 16,
        &t->transport, t) == CP_BAD);
    CHECK(!t->f.state.quarantined && packet(&t->f, body)->alive && !t->f.reads); free(copy);
    pid_t child = fork(); CHECK(child >= 0);
    if (!child) {
        int rc = release_call(t, body);
        _exit(rc == CP_BAD && !t->f.sends && t->f.state.release.requested == 0 ? 0 : 1);
    }
    int status; CHECK(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    CHECK(!t->f.state.quarantined && !t->f.sends); release_done(t);
    t = release_init(1, 1);
    struct cp_mp_state *original = t->mp, *mpcopy = malloc(sizeof(*mpcopy)); CHECK(mpcopy); *mpcopy = *original;
    t->f.state.mp = mpcopy;
    release_rejected(t, release_request(t, 0x77), CP_BAD);
    t->f.state.mp = original; free(mpcopy); release_done(t);
    t = release_init(1, 1);
    t->f.state.release.requested = 0x10000001; t->f.state.release.suppressed = 0x10000000;
    t->f.state.release.effective = 1;
    CHECK(!release_call(t, release_request(t, 0x12345678)));
    CHECK(t->f.state.release.requested == 0x10008001 && t->f.state.release.suppressed == 0x10000000);
    CHECK(t->f.state.release.effective == 0x8001 && !t->f.state.release.hold_known && !t->f.state.release.other_known);
    release_receiver(t, 0x12345678); release_done(t);
}
static void release_unlock(void)
{
    struct release_fixture *t=release_init(1,1);
    cp_u32 set_cookie=0x80000002u,clear_cookie=0x80000009u;
    CHECK(!release_call(t,release_request(t,set_cookie)));release_receiver(t,set_cookie);
    unsigned char *body=release_request(t,clear_cookie);body[12]=0;
    CHECK(!release_call(t,body));
    CHECK(!t->f.state.release.requested && !t->f.state.release.effective && !t->f.state.release.suppressed);
    CHECK(t->f.state.release.accepted==2 && t->f.state.release.reply_enqueued==2 &&
          t->f.state.release.request_retired==2 && t->f.state.release.resource_completed==0);
    CHECK(t->f.state.last.command==0x403d && t->f.state.last.raw_bytes==16 &&
          t->f.state.last.release_cookie==clear_cookie && t->f.state.last.request_owner==CP_OWNER_FREED);
    release_receiver(t,clear_cookie);
    unsigned char *repeat=release_request(t,clear_cookie+1);repeat[12]=0;
    CHECK(!release_call(t,repeat));
    CHECK(!t->f.state.release.requested && !t->f.state.release.effective &&
          t->f.state.release.accepted==3 && t->f.state.release.request_retired==3 &&
          t->f.state.last.request_owner==CP_OWNER_FREED && !t->f.state.release.resource_completed);
    release_receiver(t,clear_cookie+1);
    release_done(t);
}
static void release_before_mp_bind(void)
{
    /* The AP holds the CAP records before it registers the MP models (run
     * ap-batch-v79-20261109-150643: mp_bound=0 at the first 0x403d). Before bind there is no
     * registry, so only the two real CAP-table passes are evidence and the counters say so. */
    struct release_fixture *t = release_init(1, 0);
    stage(&t->f, 4);
    t->f.reads = t->f.writes = t->f.queue_checks = t->f.allocations = t->f.sends = t->f.frees = 0;
    t->f.receiver_frees = t->f.publishes = t->infos = t->interrupts = 0;
    CHECK(!t->mp->bound && t->f.state.owner_bound && t->f.state.phase == CP_ENABLED);
    CHECK(!release_call(t, release_request(t, 0x80000002u)));
    struct cp_release_state *r = &t->f.state.release;
    CHECK(r->requested == 0x8000 && r->effective == 0x8000 && r->accepted == 1);
    /* Two complete CAP-table passes per accepted request, and no MP reads in this window. */
    CHECK(r->inventory_unbound == 2 && !r->inventory_checks && !r->no_frame_reads);
    CHECK(r->table_bytes_checked == 0x10000u && r->reply_enqueued == 1 && r->request_retired == 1);
    CHECK(t->f.state.last.release_inventory_rc == 0 && t->f.state.last.request_owner == CP_OWNER_FREED);
    release_receiver(t, 0x80000002u);
    /* The same state then passes the full MP cross-check once the AP binds the models. */
    {
        void *p = message(&t->f, MPS_QID, 8, MPS_SOURCE); p32((unsigned char *)p + 4, 8);
        CHECK(!cp_mp_dispatch(&t->f.state, &t->f.actor, 0, MPS_QID, MPS_SOURCE, p, 8, &t->transport, t));
        struct packet *m = packet(&t->f, t->f.enqueued);
        m->queued = 0; t->f.enqueued = NULL; CHECK(!release(&t->f, m->qid, m->body));
        t->f.receiver_frees++;
    }
    CHECK(t->mp->bound);
    {
        unsigned char *clear = release_request(t, 0x80000009u); clear[12] = 0;
        CHECK(!release_call(t, clear));
    }
    CHECK(r->inventory_checks == 2 && r->inventory_unbound == 2 && r->no_frame_reads == 4);
    CHECK(r->table_bytes_checked == 0x20000u && r->accepted == 2 && r->request_retired == 2);
    CHECK(!r->requested && !r->effective && !r->resource_completed);
    release_receiver(t, 0x80000009u);
    CHECK(!cp_release_inventory_guard(&t->f.state, &t->f.actor, &t->transport, t));
    release_done(t);
}
static void release_before_first_fullsync(void)
{
    static const unsigned models[]={16,20,21,22,25,26,27};
    static const unsigned sizes[]={628,20,16,24,12,4,16};
    for (unsigned fault=0;fault<5;fault++) {
        struct release_fixture *t=release_init(1,0);
        stage(&t->f,4);
        unsigned char *update=message(&t->f,MPS_QID,CP_MP_UPDATE_BYTES,CP_MP_UPDATE_SOURCE);
        unsigned at=8;
        p32(update+4,CP_MP_UPDATE_DECLARED_BYTES);
        for (unsigned i=0;i<7;i++) {
            p32(update+at,models[i]); p32(update+at+4,sizes[i]); at+=8+sizes[i];
        }
        CHECK(at==CP_MP_UPDATE_BYTES);
        CHECK(!cp_mp_dispatch(&t->f.state,&t->f.actor,0,MPS_QID,CP_MP_UPDATE_SOURCE,
                              update,CP_MP_UPDATE_BYTES,&t->transport,t));
        CHECK(t->mp->bound && !t->mp->registry.fullsync_flag && t->mp->control.current_state==MPC_INIT);
        CHECK(t->mp->update.committed==1 && !t->mp->pending && !t->mp->quarantined && !t->mp->update.active);
        t->f.reads=t->f.writes=t->f.publishes=t->f.sends=0;
        if (fault==1) t->mp->registry.fullsync_flag=2;
        if (fault==2) t->mp->registry.control_state=t->mp->control.current_state=MPC_WAIT_FINAL_SCREEN;
        if (fault==3) t->mp->no_frame.held_buffers=1;
        if (fault==4) t->mp->control.pending_actions=1;
        unsigned char *body=release_request(t,0x80000023u);
        if (fault) {
            release_rejected(t,body,CP_BAD);
            CHECK(!t->f.sends);
        } else {
            CHECK(!release_call(t,body)); release_receiver(t,0x80000023u);
            CHECK(!t->mp->registry.fullsync_flag && t->mp->control.current_state==MPC_INIT);
            CHECK(t->f.state.release.inventory_checks==2 && t->f.state.release.no_frame_reads==4);
            CHECK(t->f.state.release.requested==0x8000u && !t->f.state.release.resource_completed);
            void *request=message(&t->f,MPS_QID,8,MPS_SOURCE); p32((unsigned char *)request+4,8);
            CHECK(!cp_mp_dispatch(&t->f.state,&t->f.actor,0,MPS_QID,MPS_SOURCE,request,8,&t->transport,t));
            struct packet *reply=packet(&t->f,t->f.enqueued);
            reply->queued=0; t->f.enqueued=NULL; CHECK(!release(&t->f,reply->qid,reply->body));
            CHECK(t->mp->registry.fullsync_flag==1 && t->mp->control.current_state==MPC_WAIT_FINAL_SCREEN);
            body=release_request(t,0x80000024u); body[12]=0;
            CHECK(!release_call(t,body)); release_receiver(t,0x80000024u);
            CHECK(!t->f.state.release.requested && !t->f.state.release.resource_completed);
        }
        release_done(t);
    }
}
static void reset403e_cases(void)
{
    struct release_fixture *t=release_init(1,1);
    for (unsigned n=0;n<2;n++) {
        cp_u32 cookie=0x80000030u+n;
        unsigned char *body=message(&t->f,CP_RELEASE_QID,12,CP_RELEASE_SOURCE);
        body[0]=5; p16(body+2,0x403e); p32(body+4,cookie); p32(body+8,0x00010f01u);
        for (unsigned i=0;i<6;i++) t->f.state.release.reset_controls[i]=0x101u+i;
        CHECK(!release_call(t,body));
        struct cp_release_state *r=&t->f.state.release;
        for (unsigned i=0;i<6;i++) CHECK(!r->reset_controls[i]);
        CHECK(r->reset_ap_priority==1 && r->reset_issued==1 && r->reset_tail_pending==1);
        CHECK(r->reset_last_cookie==cookie && r->reset_accepted==n+1 &&
              r->reset_replies==n+1 && r->reset_retired==n+1);
        CHECK(!r->resource_completed && !r->accepted && !r->requested && !r->effective);
        CHECK(t->f.state.last.published && t->f.state.last.request_owner==CP_OWNER_FREED);
        unsigned char expected[16]={1,0,0x3e,0x40,0,0,0,0,0,0xf0,0,0,0xff,0xff,0xff,0xff};
        p32(expected+4,cookie);
        struct packet *reply=packet(&t->f,t->f.enqueued);
        CHECK(reply->qid==CP_RELEASE_SOURCE && reply->bytes==16 && reply->queued &&
              word((unsigned char *)reply->body-12)==CP_RELEASE_QID && !memcmp(reply->body,expected,16));
        reply->queued=0; t->f.enqueued=NULL; CHECK(!release(&t->f,reply->qid,reply->body));
    }
    release_done(t);
    for (unsigned fault=0;fault<18;fault++) {
        t=release_init(1,1);
        unsigned char *body=message(&t->f,CP_RELEASE_QID,12,CP_RELEASE_SOURCE);
        body[0]=5; p16(body+2,0x403e); p32(body+4,0x80000030u); p32(body+8,0x00010f01u);
        if (fault<6) t->f.state.release.reset_controls_known^=1u<<fault;
        else switch (fault) {
        case 6:t->f.state.release.notification_slots_active[14]=1;break;
        case 7:t->f.state.release.notification_slots_known^=1;break;
        case 8:t->f.state.release.reset_initial_writes--;break;
        case 9:t->f.state.release.reset_initial_readbacks--;break;
        case 10:t->f.state.release.reset_accepted=(cp_u64)-1;break;
        case 11:p32(body+8,1);break;
        case 12:t->f.fail_send=1;break;
        case 13:t->alloc_fault=1;break;
        case 14:t->alloc_fault=5;break;
        case 15:t->f.fail_request_free=1;break;
        case 16:t->f.actor.self_exec_id++;break;
        case 17:t->f.state.release.reset_ap_priority=2;break;
        }
        struct cp_release_state before=t->f.state.release;
        CHECK(release_call(t,body)!=0 && t->f.state.quarantined && !t->f.state.pending);
        CHECK(!t->f.state.release.resource_completed);
        if (fault==15) {
            CHECK(t->f.state.last.published && t->f.state.last.request_owner==CP_OWNER_UNCERTAIN);
            CHECK(t->f.state.release.reset_tail_pending && t->f.enqueued && packet(&t->f,body)->alive);
        } else CHECK(!t->f.state.last.published && !memcmp(&before,&t->f.state.release,sizeof(before)));
        release_done(t);
    }
}
static void notification40a5_cases(void)
{
    for (unsigned variant=0;variant<4;variant++) {
        struct release_fixture *t=release_init(1,1);
        struct cp_release_state before=t->f.state.release;
        struct mpc_control control=t->mp->control;
        cp_u64 frees=t->f.state.request_frees;
        unsigned char *body=message(&t->f,CP_RELEASE_QID,12,CP_RELEASE_SOURCE);
        body[0]=5; p16(body+2,0x40a5); p32(body+4,variant ? 0xffffffffu:0x80000028u);
        if (variant==1) t->reenter_at=1;
        if (variant==2) t->f.fail_request_free=1;
        if (variant==3) t->send_action=5;
        int rc=release_call(t,body);
        if (!variant && rc) fprintf(stderr,"40a5 variant=%u rc=%d stage=%d known=%x writes=%llu reads=%llu metadata=%d\n",
            variant,rc,t->f.state.last.release_stage,t->f.state.release.notification_slots_known,
            (unsigned long long)t->f.state.release.notification_slot_writes,
            (unsigned long long)t->f.state.release.notification_slot_readbacks,t->f.state.last.release_metadata_rc);
        if (!variant) CHECK(!rc);
        else CHECK(rc && t->f.state.quarantined);
        CHECK(!t->f.allocations && !t->f.sends && !t->f.queue_checks && !t->f.enqueued);
        CHECK(!t->f.state.last.published && !t->f.state.last.reply_bytes && !t->f.state.pending);
        CHECK(!memcmp(&control,&t->mp->control,sizeof(control)));
        CHECK(t->f.state.release.requested==before.requested &&
              t->f.state.release.suppressed==before.suppressed &&
              !t->f.state.release.resource_completed);
        CHECK(t->f.state.release.notification_slots_known==0x7fffu &&
              t->f.state.release.notification_slot_writes==15 &&
              t->f.state.release.notification_slot_readbacks==15);
        if (variant==1 || variant==2) {
            CHECK(t->f.state.last.request_owner==(variant==1 ? CP_OWNER_CALLER:CP_OWNER_UNCERTAIN) && packet(&t->f,body)->alive);
            CHECK(t->f.state.release.notification_checks==before.notification_checks);
        } else {
            CHECK(t->f.state.last.request_owner==CP_OWNER_FREED && t->f.state.request_frees==frees+1);
            CHECK(t->f.state.release.notification_checks==before.notification_checks+1);
            CHECK(t->f.frees==1);
        }
        release_done(t);
    }
    for (unsigned fault=0;fault<40;fault++) {
        struct release_fixture *t=release_init(1,1);
        unsigned char *body=message(&t->f,CP_RELEASE_QID,12,CP_RELEASE_SOURCE);
        body[0]=5; p16(body+2,0x40a5); p32(body+4,0x80000028u);
        if (fault<15) t->f.state.release.notification_slots_active[fault]=1;
        else if (fault<30) t->f.state.release.notification_slots_known^=1u<<(fault-15);
        else switch (fault) {
        case 30:t->f.state.release.notification_slot_writes--;break;
        case 31:t->f.state.release.notification_slot_readbacks--;break;
        case 32:t->f.state.release.notification_checks=(cp_u64)-1;break;
        case 33:t->f.actor.self_exec_id++;break;
        case 34:p32(body-12,0x80020003u);break;
        case 35:p32(body+8,1);break;
        case 36:t->info_at=1;t->info_fault=3;break;
        case 37:t->interrupt_at=1;break;
        case 38:t->info_at=1;t->info_fault=5;break;
        case 39:t->f.state.borrowers=1;break;
        }
        struct cp_release_state before=t->f.state.release;
        CHECK(release_call(t,body)!=0);
        CHECK(!memcmp(&before,&t->f.state.release,sizeof(before)) && packet(&t->f,body)->alive);
        CHECK(!t->f.allocations && !t->f.sends && !t->f.frees && !t->f.queue_checks && !t->f.state.pending);
        t->f.actor.self_exec_id=1; t->f.state.borrowers=0;
        release_done(t);
    }
}
static void release_cases(void)
{
    reset403e_cases(); notification40a5_cases();
    release_profiles(); release_success(); release_invalid(); release_table_cases(); release_unlock();
    release_queue_shapes(); release_failures(); release_copies_and_fork(); release_before_mp_bind();
    release_before_first_fullsync();
}
