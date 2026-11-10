/* SPDX-License-Identifier: GPL-2.0-only */
/* Included after release_cases.h; reuse real stream2 lease, packet pool and MP transport. */
#define SEL12(m) (&(m)->slot[0x12])
static void *selector_request(struct release_fixture *t, cp_u32 cookie)
{
    unsigned char *p = message(&t->f, CP_SELECTOR_QID, 16, CP_SELECTOR_SOURCE);
    p[0] = 5; p16(p + 2, 0x4037); p32(p + 4, cookie); p[8] = 0x12;
    p32(p + 12, 0xffffffffu);
    return p;
}
static int selector_call(struct release_fixture *t, void *p)
{
    t->input = p;
    return cp_dispatch(&t->f.state, &t->f.actor, 0, CP_SELECTOR_QID,
        word((unsigned char *)p - 12), p, (int)word((unsigned char *)p - 8), &t->transport, t);
}
static void selector_nested(struct release_fixture *t)
{
    void *p = selector_request(t, 0x55);
    t->f.nested_request = p;
    CHECK(cp_dispatch(&t->f.state, &t->f.actor, 0, CP_SELECTOR_QID, CP_SELECTOR_SOURCE,
        p, 16, &t->transport, t) == CP_BUSY);
    CHECK(t->f.state.pending && packet(&t->f, p)->alive);
}
static int selector_interrupt(void *c)
{
    struct release_fixture *t = c;
    t->interrupts++;
    if (t->reenter_at == t->interrupts) selector_nested(t);
    if (t->interrupt_at == t->interrupts) return -92;
    return t->late ? t->late : (int)t->f.state.quarantined;
}
static int selector_info(void *c, void *body, cp_u32 *source, int *bytes)
{
    struct release_fixture *t = c;
    int rc = release_info(c, body, source, bytes);
    struct cp_selector_state *m = &t->f.state.selector;
    if (t->infos == t->info_at) switch (t->info_fault) {
    case 6: SEL12(m)->flag = 1; break;
    case 7: SEL12(m)->flag_known = 0; break;
    case 8: SEL12(m)->token ^= 1; break;
    case 9: m->resource++; break;
    case 10: m->origin++; break;
    case 11: SEL12(m)->token_known = 2; break;
    case 12: SEL12(m)->revision++; break;
    case 13: m->initial_readbacks++; break;
    case 14: m->tail_pending ^= 1; break;
    case 15: m->event_sent = 1; break;
    case 16: m->resource_completed = 1; break;
    case 17: m->accepted++; break;
    case 18: m->readbacks++; break;
    case 19: m->owner = NULL; break;
    case 20: m->lease_generation++; break;
    case 21: m->instance_generation++; break;
    case 22: p32((unsigned char *)body - 12, CP_SELECTOR_SOURCE + 1); (*source)++; break;
    case 23: p32((unsigned char *)body - 8, 15); (*bytes)--; break;
    }
    return rc;
}
static struct release_fixture *selector_init(void)
{
    struct release_fixture *t = release_init(1, 0);
    cp_u64 generation = t->f.state.instance_generation;
    CHECK(t->f.state.phase == CP_BOUND && !t->mp->bound);
    CHECK(!cp_selector_create(&t->f.state, CP_SELECTOR_PROFILE));
    CHECK(t->f.state.instance_generation == generation);
    stage(&t->f, 4);
    void *p = message(&t->f, MPS_QID, 8, MPS_SOURCE); p32((unsigned char *)p + 4, 8);
    CHECK(!cp_mp_dispatch(&t->f.state, &t->f.actor, 0, MPS_QID, MPS_SOURCE, p, 8, &t->transport, t));
    struct packet *m = packet(&t->f, t->f.enqueued);
    CHECK(m->qid == MPS_DESTINATION && m->bytes == CP_MP_BYTES && word(m->body) == 1);
    CHECK(word((unsigned char *)m->body + 8) == 7 && word((unsigned char *)m->body + 12) == 8);
    CHECK(!memcmp((unsigned char *)m->body + 16, "\xff\xff\xff\xff\0\0\0\0", 8));
    m->queued = 0; t->f.enqueued = NULL; CHECK(!release(&t->f, m->qid, m->body));
    CHECK(t->mp->bound && t->mp->control.current_state == MPC_WAIT_FINAL_SCREEN);
    t->transport.interrupted = selector_interrupt; t->transport.message_info = selector_info;
    t->f.reads = t->f.writes = t->f.queue_checks = t->f.allocations = t->f.sends = t->f.frees = 0;
    t->f.receiver_frees = t->f.publishes = t->infos = t->interrupts = 0;
    return t;
}
static void selector_business(const struct cp_state *before, struct release_fixture *t,
                              struct cp_mp_state *mp_before, const unsigned char *table)
{
    struct cp_release_state actual = t->f.state.release;
    actual.inventory_checks = before->release.inventory_checks;
    actual.no_frame_reads = before->release.no_frame_reads;
    actual.table_bytes_checked = before->release.table_bytes_checked;
    CHECK(!memcmp(&actual, &before->release, sizeof(actual)));
    CHECK(!memcmp(&before->hdmi, &t->f.state.hdmi, sizeof(before->hdmi)));
    CHECK(!memcmp(&before->audio, &t->f.state.audio, sizeof(before->audio)));
    CHECK(!memcmp(&before->imaging, &t->f.state.imaging, sizeof(before->imaging)));
    CHECK(!memcmp(&before->cec, &t->f.state.cec, sizeof(before->cec)));
    CHECK(!memcmp(&before->lease, &t->f.state.lease, sizeof(before->lease)));
    CHECK(!memcmp(&before->owner, &t->f.state.owner, sizeof(before->owner)));
    CHECK(before->instance_generation == t->f.state.instance_generation);
    mp_before->work = t->mp->work; mp_before->model_work = t->mp->model_work;
    CHECK(!memcmp(mp_before, t->mp, sizeof(*mp_before)));
    CHECK(!memcmp(table, t->f.alias + t->f.offset, CP_TABLE_BYTES));
    CHECK(!t->f.allocations && !t->f.sends && !t->f.queue_checks && !t->f.enqueued);
    CHECK(!t->f.writes && !t->f.publishes);
}
static void selector_success(void)
{
    static const cp_u32 tokens[] = {0x8000000au, 0, 0xffffffffu, 0x01234567u, 0x8000000au};
    for (unsigned known = 0; known < 2; ++known) {
        struct release_fixture *t = selector_init();
        struct cp_selector_state *m = &t->f.state.selector;
        CHECK(m->owner == &t->f.state && m->resource == (cp_u64)(unsigned long)m);
        CHECK(m->origin == CP_SELECTOR_ORIGIN && CP_SELECTOR_SLOTS == 26);
        CHECK(SEL12(m)->flag_known == 1 && !SEL12(m)->flag && !SEL12(m)->token_known && !SEL12(m)->token);
        CHECK(m->initial_writes == CP_SELECTOR_SLOTS && m->initial_readbacks == CP_SELECTOR_SLOTS);
        CHECK(!m->accepted && !m->readbacks && !SEL12(m)->revision && !m->tail_pending);
        SEL12(m)->token = 0xdeadbeefu; SEL12(m)->token_known = known;
        struct cp_state *before = malloc(sizeof(*before)); CHECK(before); *before = t->f.state;
        struct cp_mp_state *mp_before = malloc(sizeof(*mp_before)); CHECK(mp_before); *mp_before = *t->mp;
        unsigned char *table = malloc(CP_TABLE_BYTES); CHECK(table);
        memcpy(table, t->f.alias + t->f.offset, CP_TABLE_BYTES);
        for (unsigned i = 0; i < sizeof(tokens) / sizeof(tokens[0]); ++i) {
            unsigned char *p = selector_request(t, tokens[i]);
            unsigned char raw[16]; memcpy(raw, p, 16);
            CHECK(!selector_call(t, p));
            const struct cp_record *r = &t->f.state.last;
            CHECK(SEL12(m)->flag == 0 && SEL12(m)->flag_known == 1 && SEL12(m)->token == tokens[i] && SEL12(m)->token_known == 1);
            CHECK(SEL12(m)->revision == i + 1 && m->accepted == i + 1 && m->readbacks == 2 * (i + 1));
            CHECK(m->tail_pending == 1 && !m->event_sent && !m->resource_completed);
            CHECK(r->raw_bytes == 16 && r->command == 0x4037 && !memcmp(r->raw, raw, 16));
            CHECK(r->request_owner == CP_OWNER_FREED && r->request_free_rc == 0 && !r->published);
            CHECK(r->reply_owner == CP_OWNER_NONE && !r->reply_pointer && !r->reply_bytes);
            CHECK(r->queue_rc == CP_NOT_CALLED && r->allocate_rc == CP_NOT_CALLED && r->send_rc == CP_NOT_CALLED);
            CHECK(r->release_cookie == tokens[i] && r->release_metadata_rc == 0 && r->release_inventory_rc == 0);
            CHECK(r->setter_rc == 0 && r->readback_rc == 0 && r->rollback_rc == CP_NOT_CALLED);
            CHECK(t->f.state.release.inventory_checks == 2 * (i + 1));
            CHECK(t->f.state.release.no_frame_reads == 4 * (i + 1));
            CHECK(t->f.state.release.table_bytes_checked == 0x10000u * (i + 1));
            CHECK(t->f.reads == 260 * (i + 1) && t->f.frees == i + 1);
            CHECK(t->f.state.request_frees == before->request_frees + i + 1 && t->f.state.replies == before->replies);
            CHECK(t->f.state.phase == CP_ENABLED && !t->f.state.pending && !t->f.state.quarantined);
            selector_business(before, t, mp_before, table);
        }
        free(table); free(mp_before); free(before); release_done(t);
    }
}
static int selector_rejected(struct release_fixture *t, void *body, int expected)
{
    struct cp_selector_state before = t->f.state.selector;
    struct cp_state *business = malloc(sizeof(*business)); CHECK(business); *business = t->f.state;
    struct cp_mp_state *mp_before = malloc(sizeof(*mp_before)); CHECK(mp_before); *mp_before = *t->mp;
    unsigned char input[16]; memcpy(input, body, 16);
    unsigned char *table = malloc(CP_TABLE_BYTES); CHECK(table);
    memcpy(table, t->f.alias + t->f.offset, CP_TABLE_BYTES);
    int rc = selector_call(t, body);
    if (!rc || (expected && rc != expected))
        fprintf(stderr, "selector reject expected=%d actual=%d reads=%u infos=%u interrupts=%u fault=%d reenter_at=%u read_action=%d quarantine=%u case=%u\n",
            expected, rc, t->f.reads, t->infos, t->interrupts, t->info_fault, t->reenter_at, t->read_action, t->f.state.quarantined, t->selector_case);
    CHECK(rc && (!expected || rc == expected));
    CHECK(t->f.state.quarantined && !t->f.state.pending && !t->f.state.last.published);
    CHECK(!memcmp(&before, &t->f.state.selector, sizeof(before)));
    CHECK(t->f.state.last.request_owner == CP_OWNER_CALLER && packet(&t->f, body)->alive);
    CHECK(t->f.state.last.request_pointer == (cp_u64)(unsigned long)body);
    CHECK(t->f.state.last.error == rc && t->f.state.last.request_free_rc == CP_NOT_CALLED);
    CHECK(!memcmp(input, body, 16) || t->info_fault == 4);
    CHECK(!memcmp(t->f.state.last.raw, input, t->f.state.last.raw_bytes));
    if (t->read_action == 1) {
        CHECK(t->f.alias[t->f.offset + CP_TABLE_BYTES - 1] == 1);
        table[CP_TABLE_BYTES - 1] = 1;
    }
    if (t->read_action == 2) {
        CHECK(t->mp->no_frame.held_buffers == 1);
        mp_before->no_frame.held_buffers = 1;
    }
    selector_business(business, t, mp_before, table);
    free(table); free(mp_before); free(business);
    return rc;
}
static void selector_profiles(void)
{
    CHECK(cp_selector_parameters_valid(CP_SELECTOR_DISABLED) && cp_selector_parameters_valid(CP_SELECTOR_PROFILE));
    CHECK(!cp_selector_parameters_valid(NULL) && !cp_selector_parameters_valid("virtual-ui-selector4037"));
    CHECK(cp_selector_create(NULL, CP_SELECTOR_PROFILE) == CP_BAD);
    struct release_fixture *t = release_init(1, 0);
    struct cp_selector_state fresh = {0};
    CHECK(!memcmp(&t->f.state.selector, &fresh, sizeof(fresh)));
    CHECK(cp_selector_create(&t->f.state, NULL) == CP_BAD);
    CHECK(!cp_selector_create(&t->f.state, CP_SELECTOR_DISABLED));
    CHECK(!memcmp(&t->f.state.selector, &fresh, sizeof(fresh)));
    CHECK(!cp_selector_routed(&t->f.state, CP_SELECTOR_QID));
    CHECK(!cp_selector_create(&t->f.state, CP_SELECTOR_PROFILE));
    CHECK(cp_selector_create(&t->f.state, CP_SELECTOR_PROFILE) == CP_BAD);
    CHECK(cp_selector_create(&t->f.state, CP_SELECTOR_DISABLED) == CP_BAD);
    CHECK(cp_selector_routed(&t->f.state, CP_SELECTOR_QID));
    CHECK(!cp_selector_routed(NULL, CP_SELECTOR_QID) && !cp_selector_routed(&t->f.state, CP_SELECTOR_QID + 1));
    release_done(t);
    t = release_init(1, 1);
    void *body = selector_request(t, 0x8000000au);
    CHECK(selector_call(t, body) == CP_BAD && packet(&t->f, body)->alive);
    CHECK(!t->f.state.selector.enabled && !t->f.allocations && !t->f.reads);
    CHECK(cp_selector_create(&t->f.state, CP_SELECTOR_PROFILE) == CP_BAD); release_done(t);
    for (unsigned n = 0; n < 32; ++n) {
        t = release_init(1, 0);
        switch (n) {
        case 0: t->f.state.phase = CP_ENABLED; break;
        case 1: t->f.state.owner_bound = 1; break;
        case 2: t->f.state.requests = 1; break;
        case 3: t->f.state.pending = 1; break;
        case 4: t->f.state.quarantined = 1; break;
        case 5: t->f.state.lease_published = 1; break;
        case 6: t->f.state.mp = NULL; break;
        case 7: t->mp->bound = 1; break;
        case 8: t->mp->enabled = 0; break;
        case 9: t->mp->parent = NULL; break;
        case 10: t->mp->lease.generation++; break;
        case 11: t->mp->pending = 1; break;
        case 12: t->mp->quarantined = 1; break;
        case 13: t->f.state.release.enabled = 0; break;
        case 14: t->f.state.release.initialized = 0; break;
        case 15: t->f.state.release.owner = NULL; break;
        case 16: t->f.state.release.requested = t->f.state.release.effective = 0x8000; break;
        case 17: t->f.state.release.initial_readbacks = 0; break;
        case 18: t->f.state.release.accepted = 1; break;
        case 19: t->f.state.release.arbiter_pending = 1; break;
        case 20: t->f.state.release.inventory_checks = 1; break;
        case 21: t->f.state.release.cookie_tag = 0; break;
        case 22: t->f.state.audio.enabled = 0; break;
        case 23: t->f.state.display_enabled = 0; break;
        case 24: t->f.state.imaging.enabled = 0; break;
        case 25: t->f.state.lease.generation++; break;
        case 26: t->f.state.instance_generation++; break;
        case 27: t->f.state.lease.bytes--; break;
        case 28: t->mp->identity.instance++; break;
        case 29: t->mp->identity.generation++; break;
        case 30: t->f.state.release.hold_known = 1; break;
        case 31: t->f.state.selector.origin = 1; break;
        }
        CHECK(cp_selector_create(&t->f.state, CP_SELECTOR_PROFILE) == CP_BAD);
        CHECK(!t->f.state.selector.initialized); release_done(t);
    }
}
static void selector_invalid(void)
{
    for (unsigned n = 0; n < 108; ++n) {
        struct release_fixture *t = selector_init();
        unsigned char *body = selector_request(t, 0x8000000au);
        struct cp_selector_state *m = &t->f.state.selector;
        t->selector_case = n;
        switch (n) {
        case 0: t->f.state.phase = CP_HEADER_SYNCED; break;
        case 1: t->f.state.lease_published = 0; break;
        case 2: t->f.state.producers = 1; break;
        case 3: t->f.state.borrowers = 1; break;
        case 4: t->f.actor.tgid++; break;
        case 5: t->f.actor.start_time++; break;
        case 6: t->f.actor.start_boottime++; break;
        case 7: t->f.actor.self_exec_id++; break;
        case 8: t->f.actor.leader_cookie++; break;
        case 9: t->f.actor.mm_cookie++; break;
        case 10: t->f.actor.is_im = 0; break;
        case 11: t->f.state.owner_bound = 0; break;
        case 12: t->f.state.instance_generation++; break;
        case 13: t->f.state.lease.generation++; break;
        case 14: t->f.state.lease.logical++; break;
        case 15: t->f.state.lease.physical++; break;
        case 16: t->f.state.lease.bytes--; break;
        case 17: m->owner = NULL; break;
        case 18: m->resource++; break;
        case 19: m->lease_generation++; break;
        case 20: m->instance_generation++; break;
        case 21: m->origin++; break;
        case 22: SEL12(m)->revision = (cp_u64)-1; break;
        case 23: m->enabled = 2; break;
        case 24: m->initialized = 0; break;
        case 25: SEL12(m)->flag_known = 0; break;
        case 26: SEL12(m)->flag_known = 2; break;
        case 27: SEL12(m)->token_known = 2; break;
        case 28: SEL12(m)->flag = 1; break;
        case 29: SEL12(m)->flag = 0xff; break;
        case 30: m->initial_writes++; break;
        case 31: m->initial_readbacks = 0; break;
        case 32: m->tail_pending = 2; break;
        case 33: m->event_sent = 1; break;
        case 34: m->resource_completed = 1; break;
        case 35: m->accepted = (cp_u64)-1; break;
        case 36: SEL12(m)->revision = (cp_u64)-1; break;
        case 37: m->readbacks = (cp_u64)-2; break;
        case 38: t->f.state.requests = (cp_u64)-1; break;
        case 39: t->f.state.request_frees = (cp_u64)-1; break;
        case 40: t->f.state.release.enabled = 0; break;
        case 41: t->f.state.release.initialized = 0; break;
        case 42: t->f.state.release.owner = NULL; break;
        case 43: t->f.state.release.lease_generation++; break;
        case 44: t->f.state.release.instance_generation++; break;
        case 45: t->f.state.release.requested_known = 0; break;
        case 46: t->f.state.release.suppressed_known = 0; break;
        case 47: t->f.state.release.deferred_known = 0; break;
        case 48: t->f.state.release.deferred_outstanding = 1; break;
        case 49: t->f.state.release.cookie_tag_known = 0; break;
        case 50: t->f.state.release.cookie_tag = 0; break;
        case 51: t->f.state.release.resource_completed = 1; break;
        case 52: t->f.state.release.effective = 1; break;
        case 53: t->f.state.release.inventory_checks = (cp_u64)-1; break;
        case 54: t->f.state.release.no_frame_reads = (cp_u64)-2; break;
        case 55: t->f.state.release.table_bytes_checked = (cp_u64)-0x8000u; break;
        case 56: t->mp->no_frame.available_frames = 1; break;
        case 57: t->mp->no_frame.held_buffers = 1; break;
        case 58: t->mp->no_frame.identity.instance++; break;
        case 59: t->mp->no_frame.resource++; break;
        case 60: t->mp->no_frame.revision++; break;
        case 61: t->mp->no_frame.initialized = 0; break;
        case 62: t->mp->registry.slots[7].payload[0] ^= 1; break;
        case 63: t->mp->registry.slots[7].origin = MPS_OPAQUE; break;
        case 64: t->mp->registry.slots[7].resource++; break;
        case 65: t->mp->registry.profile = MPS_SOURCE_INVENTORY; break;
        case 66: t->mp->registry.slots[8].presence = MPS_SLOT_UNKNOWN; break;
        case 67: t->mp->registry.slots[8].presence = MPS_SLOT_PRESENT; break;
        case 68: t->mp->registry.slots[0].presence = MPS_SLOT_UNKNOWN; break;
        case 69: t->mp->control.pending_actions = 1; break;
        case 70: t->mp->control.reserved = 1; break;
        case 71: t->mp->control.initialized = 0; break;
        case 72: t->mp->control.owner.actor++; break;
        case 73: t->mp->identity.instance++; break;
        case 74: t->mp->identity.generation++; break;
        case 75: t->mp->lease.generation++; break;
        case 76: t->mp->actor.mm_cookie++; break;
        case 77: t->mp->pending = 1; break;
        case 78: t->mp->quarantined = 1; break;
        case 79: t->mp->parent = NULL; break;
        case 80: t->mp->actor.self_exec_id++; break;
        case 81: t->f.audio_identity_fault = 11; break;
        case 82: t->mp->registry.identity.actor++; break;
        case 83: t->mp->registry.slots[10].initialized = 0; break;
        case 84: t->mp->control_owner.actor++; break;
        case 85: p32(body - 12, CP_SELECTOR_SOURCE + 1); break;
        case 86: p32(body - 8, 15); break;
        case 87: p32(body - 8, 17); break;
        case 88: body[0] = 1; break;
        case 89: body[1] = 1; break;
        case 90: body[2]++; break;
        /* The local model covers exactly the 26 slots the original scanner visits. */
        case 91: body[8] = 26; break;
        case 92: body[8] = 0x1a; break;
        case 93: body[8] = 0x40; break;
        case 94: body[8] = 0xff; break;
        case 95: m->slot[0].flag = 1; break;
        case 96: m->slot[25].flag_known = 0; break;
        case 97: m->slot[3].token_known = 2; break;
        case 98: m->slot[9].revision = (cp_u64)-1; break;
        case 99: m->slot[25].flag = 0xff; break;
        case 100: p32(body + 12, 0); break;
        case 101: p32(body + 12, 0xfffffffeu); break;
        case 102: t->transport.read = NULL; break;
        case 103: t->transport.message_info = NULL; break;
        case 104: t->transport.dmm_identity = NULL; break;
        case 105: t->transport.release = NULL; break;
        case 106: t->transport.interrupted = NULL; break;
        case 107: t->f.state.hdmi.wrapper.parameter = NULL; break;
        }
        selector_rejected(t, body, 0); CHECK(!t->f.frees); release_done(t);
    }
}
static void selector_tables(void)
{
    for (unsigned n = 0; n < 69; ++n) {
        struct release_fixture *t = selector_init();
        size_t at = n < 64 ? 20 + n * 256 : n == 64 ? CP_TABLE_BYTES - 1 : (n - 65) * 4;
        t->f.alias[t->f.offset + at] ^= 0x80;
        selector_rejected(t, selector_request(t, 0x8000000au), CP_BAD);
        CHECK(!t->f.frees); release_done(t);
    }
    static const unsigned positions[] = {1, 2, 65, 66, 130, 131, 132, 195, 196, 260};
    for (unsigned n = 0; n < sizeof(positions) / sizeof(positions[0]); ++n)
        for (unsigned corrupt = 0; corrupt < 2; ++corrupt) {
            struct release_fixture *t = selector_init();
            if (corrupt) t->f.corrupt_read = (int)positions[n];
            else t->f.fail_read = (int)positions[n];
            selector_rejected(t, selector_request(t, 0x8000000au), corrupt ? CP_BAD : -71);
            CHECK(!t->f.frees); release_done(t);
        }
    for (unsigned action = 1; action <= 3; ++action) {
        struct release_fixture *t = selector_init();
        t->read_at = action == 1 ? 65 : 260; t->read_action = (int)action;
        selector_rejected(t, selector_request(t, 0x8000000au), 0);
        CHECK(!t->f.frees); release_done(t);
    }
}
static void selector_checkpoints(void)
{
    for (unsigned at = 1; at <= 4; ++at)
        for (unsigned fault = 1; fault <= 23; ++fault) {
            struct release_fixture *t = selector_init();
            SEL12(&t->f.state.selector)->token = 0xdeadbeefu;
            SEL12(&t->f.state.selector)->token_known = at & 1;
            t->info_at = at; t->info_fault = (int)fault;
            selector_rejected(t, selector_request(t, 0x8000000au), 0);
            CHECK(!t->f.frees);
            CHECK(SEL12(&t->f.state.selector)->token == 0xdeadbeefu && SEL12(&t->f.state.selector)->token_known == (at & 1));
            if (at >= 3) CHECK(t->f.state.last.setter_rc == 0 && t->f.state.last.rollback_rc == 0);
            struct cp_record first = t->f.state.first_failure;
            void *again = selector_request(t, 0x88);
            CHECK(selector_call(t, again) == CP_QUARANTINED && packet(&t->f, again)->alive);
            CHECK(!memcmp(&first, &t->f.state.first_failure, sizeof(first)));
            release_done(t);
        }
    for (unsigned at = 1; at <= 8; ++at) {
        struct release_fixture *t = selector_init(); t->interrupt_at = at;
        selector_rejected(t, selector_request(t, 0x8000000au), -92);
        CHECK(!t->f.frees); release_done(t);
    }
    for (unsigned at = 1; at <= 9; ++at) {
        struct release_fixture *t = selector_init(); t->reenter_at = at;
        void *p = selector_request(t, 0x8000000au);
        if (at < 9) selector_rejected(t, p, CP_QUARANTINED);
        else {
            struct cp_selector_state before = t->f.state.selector;
            CHECK(selector_call(t, p) == CP_QUARANTINED);
            CHECK(!memcmp(&before, &t->f.state.selector, sizeof(before)));
            CHECK(t->f.state.last.request_owner == CP_OWNER_FREED && t->f.frees == 1);
        }
        CHECK(t->f.state.first_failure.request_pointer == (cp_u64)(unsigned long)t->f.nested_request);
        CHECK(t->f.state.first_failure.request_owner == CP_OWNER_CALLER && packet(&t->f, t->f.nested_request)->alive);
        CHECK(t->f.state.last.request_pointer == (cp_u64)(unsigned long)p);
        CHECK(t->f.state.first_failure.error == CP_BUSY && !t->f.state.pending);
        release_done(t);
    }
}
static void selector_retirement(void)
{
    for (unsigned n = 0; n < 5; ++n) {
        struct release_fixture *t = selector_init();
        struct cp_selector_state before = t->f.state.selector;
        cp_u64 frees = t->f.state.request_frees;
        void *p = selector_request(t, 0x8000000au);
        if (!n) t->f.fail_request_free = 1;
        if (n == 1) t->interrupt_at = 9;
        if (n == 2) t->send_action = 5;
        if (n == 3) t->send_action = 4;
        if (n == 4) t->reenter_at = 9;
        int rc = selector_call(t, p);
        CHECK(rc && t->f.state.quarantined && !t->f.state.pending);
        CHECK(!memcmp(&before, &t->f.state.selector, sizeof(before)));
        CHECK(t->f.state.last.request_pointer == (cp_u64)(unsigned long)p);
        CHECK(t->f.state.last.request_owner == (n ? CP_OWNER_FREED : CP_OWNER_UNCERTAIN));
        CHECK(t->f.state.last.request_free_rc == (n ? 0 : -76));
        CHECK(t->f.state.last.control_uncertain && t->f.state.last.rollback_rc == 0);
        CHECK(!t->f.state.last.published && t->f.state.last.reply_owner == CP_OWNER_NONE);
        CHECK(t->f.frees == (n ? 1u : 0u) && t->f.state.request_frees == frees + (n ? 1 : 0));
        CHECK(t->f.state.release.accepted == 0 && t->f.state.release.request_retired == 0);
        CHECK(t->f.state.release.inventory_checks == 2 && t->f.reads == 260);
        if (!n) CHECK(packet(&t->f, p)->alive);
        else CHECK(t->f.state.last.release_interrupt_rc < 0 || n >= 3);
        struct cp_record first = t->f.state.first_failure;
        void *next = selector_request(t, 0x77);
        CHECK(selector_call(t, next) == CP_QUARANTINED && packet(&t->f, next)->alive);
        CHECK(!memcmp(&first, &t->f.state.first_failure, sizeof(first)));
        CHECK(t->f.frees == (n ? 1u : 0u));
        CHECK(!t->f.allocations && !t->f.sends && !t->f.queue_checks && !t->f.writes && !t->f.publishes);
        release_done(t);
    }
}
static void selector_copies_and_fork(void)
{
    struct release_fixture *t = selector_init();
    struct cp_state *copy = malloc(sizeof(*copy)); CHECK(copy); *copy = t->f.state;
    void *p = selector_request(t, 0x8000000au);
    CHECK(cp_dispatch(copy, &t->f.actor, 0, CP_SELECTOR_QID, CP_SELECTOR_SOURCE,
        p, 16, &t->transport, t) == CP_BAD);
    CHECK(!t->f.state.quarantined && packet(&t->f, p)->alive && !t->f.reads); free(copy);
    pid_t child = fork(); CHECK(child >= 0);
    if (!child) {
        int rc = selector_call(t, p);
        _exit(rc == CP_BAD && !t->f.frees && !SEL12(&t->f.state.selector)->token_known ? 0 : 1);
    }
    int status;
    CHECK(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    CHECK(!t->f.state.quarantined && !t->f.frees && packet(&t->f, p)->alive);
    struct cp_mp_state *original = t->mp, *mpcopy = malloc(sizeof(*mpcopy)); CHECK(mpcopy); *mpcopy = *original;
    t->f.state.mp = mpcopy;
    CHECK(selector_call(t, p) == CP_BAD && packet(&t->f, p)->alive && !t->f.frees);
    CHECK(!SEL12(&t->f.state.selector)->token_known);
    t->f.state.mp = original; free(mpcopy); release_done(t);
}
static void selector_other_commands(void)
{
    struct release_fixture *t = selector_init();
    struct cp_selector_state before = t->f.state.selector;
    CHECK(!release_call(t, release_request(t, 0x80000002u))); release_receiver(t, 0x80000002u);
    CHECK(!memcmp(&before, &t->f.state.selector, sizeof(before)));
    void *p = release_request(t, 0x80000009u); ((unsigned char *)p)[12] = 0;
    CHECK(!release_call(t, p)); release_receiver(t, 0x80000009u);
    CHECK(!memcmp(&before, &t->f.state.selector, sizeof(before)));
    t->f.allocations = t->f.sends = t->f.queue_checks = t->f.frees = t->f.reads = 0;
    CHECK(!selector_call(t, selector_request(t, 0x8000000au)));
    CHECK(t->f.state.release.accepted == 2 && !t->f.state.release.requested && !t->f.state.release.effective);
    CHECK(t->f.state.release.arbiter_pending && t->f.state.release.maintenance_pending);
    CHECK(t->f.state.selector.accepted == 1 && SEL12(&t->f.state.selector)->token == 0x8000000au);
    CHECK(!t->f.allocations && !t->f.sends && !t->f.queue_checks && t->f.frees == 1);
    release_done(t);
}
static void selector_multiple(void)
{
    struct release_fixture *t = selector_init();
    struct cp_selector_state *m = &t->f.state.selector;
    static const unsigned indexes[] = {4, 12, 0, 25};
    for (unsigned i = 0; i < sizeof(indexes) / sizeof(indexes[0]); ++i) {
        void *p = selector_request(t, 0x80000000u + i);
        ((unsigned char *)p)[8] = (unsigned char)indexes[i];
        CHECK(!selector_call(t, p));
        CHECK(m->last_index == indexes[i]);
        CHECK(m->slot[indexes[i]].token == 0x80000000u + i && m->slot[indexes[i]].token_known == 1);
        CHECK(!m->slot[indexes[i]].flag && m->slot[indexes[i]].revision == 1);
        /* Other slots keep their own token/revision: no cross-slot aliasing. */
        for (unsigned j = 0; j < sizeof(indexes) / sizeof(indexes[0]); ++j)
            if (j != i) CHECK(m->slot[indexes[j]].revision == (j < i ? 1 : 0));
    }
    CHECK(m->accepted == 4 && m->readbacks == 8 && m->tail_pending == 1);
    /* Same index again updates its own token without touching the others. */
    {
        void *p = selector_request(t, 0xdeadbeefu);
        ((unsigned char *)p)[8] = 12;
        CHECK(!selector_call(t, p));
        CHECK(m->slot[12].token == 0xdeadbeefu && m->slot[12].revision == 2);
        CHECK(m->slot[4].token == 0x80000000u && m->slot[4].revision == 1);
        CHECK(m->slot[0].token == 0x80000002u && m->slot[25].token == 0x80000003u);
    }
    release_done(t);
}
static void selector_before_mp_bind(void)
{
    /* Run 180025: selector 0x12 arrives before MP registration. The local token write and the
     * CAP-table-only inventory are still real; no downstream event is claimed. */
    struct release_fixture *t = release_init(1, 0);
    CHECK(!cp_selector_create(&t->f.state, CP_SELECTOR_PROFILE));
    stage(&t->f, 4);
    CHECK(!t->mp->bound && t->f.state.phase == CP_ENABLED);
    CHECK(!selector_call(t, selector_request(t, 0x80000012u)));
    CHECK(SEL12(&t->f.state.selector)->token_known == 1 &&
          SEL12(&t->f.state.selector)->token == 0x80000012u &&
          SEL12(&t->f.state.selector)->revision == 1);
    CHECK(t->f.state.selector.accepted == 1 && t->f.state.selector.tail_pending == 1 &&
          !t->f.state.selector.event_sent && !t->f.state.selector.resource_completed);
    CHECK(!t->f.state.quarantined && t->f.state.last.request_owner == CP_OWNER_FREED);
    release_done(t);
}
static void selector_cases(void)
{
    selector_profiles(); selector_success(); selector_invalid(); selector_tables(); selector_multiple();
    selector_checkpoints(); selector_retirement(); selector_copies_and_fork(); selector_other_commands();
    selector_before_mp_bind();
}
