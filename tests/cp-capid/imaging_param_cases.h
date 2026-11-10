/* SPDX-License-Identifier: GPL-2.0-only */
/* Table-driven imaging parameter family: local copy + dirty/event-pending + request free.
 * No reply, no RTOS event, no checker/logger execution, no downstream APPLY claim. */
static cp_u32 param_expect(const struct cp_imaging_param_field *f, const unsigned char *body)
{
    cp_u32 v = 0; unsigned i;
    for (i = 0; i < f->read_bytes; i++) v |= (cp_u32)body[f->msg_off + i] << (8 * i);
    if (f->sign && f->read_bytes < 4 && (v & (1u << (8 * f->read_bytes - 1))))
        v |= 0xffffffffu << (8 * f->read_bytes);
    if (f->write_bytes < 4) v &= (1u << (8 * f->write_bytes)) - 1;
    return v;
}
static void param_one(unsigned index, unsigned pattern, unsigned grow)
{
    const struct cp_imaging_param_entry *e = &cp_imaging_param_entries[index];
    const struct cp_imaging_param_field *f = cp_imaging_param_fields(e);
    unsigned size = e->needed + grow;
    struct imaging_fixture t; imaging_init(&t, 1);
    struct cp_imaging_params before = t.f.state.params;
    struct cp_imaging_state before_imaging = t.f.state.imaging;
    unsigned char *body = message(&t.f, CP_IMAGING_QID, size, CP_IMAGING_SOURCE);
    unsigned i;
    body[0] = 5; p16(body + 2, e->command); p32(body + 4, 0x12340000u + index);
    for (i = 8; i < size; i++) body[i] = (unsigned char)(pattern + i * 7u);
    unsigned char want[40];
    memcpy(want, body, size);   /* the request is freed on success: never read body afterwards */
    CHECK(!imaging_send(&t, 0, body));
    for (i = 0; i < e->count; i++) {
        cp_u32 expect = param_expect(&f[i], want);
        CHECK(t.f.state.params.value[f[i].slot] == expect);
    }
    CHECK(t.f.state.params.revision == before.revision + 1);
    CHECK(t.f.state.params.writes == before.writes + e->count);
    CHECK(t.f.state.params.last_command == e->command);
    CHECK(t.f.state.last.request_owner == CP_OWNER_FREED && !t.f.state.last.published);
    CHECK(t.f.state.last.raw_bytes == size && !memcmp(t.f.state.last.raw, want, size));
    CHECK(!t.f.allocations && !t.f.sends && !t.f.queue_checks && !t.f.reads && !t.f.writes);
    /* Dirty follows the original metadata+8 suppression word, not a blanket default. */
    if (cp_imaging_param_dirty(e->command)) {
        CHECK(t.f.state.imaging.common_dirty == 1 && t.f.state.imaging.dirty_pending == 1);
        CHECK(t.f.state.imaging.dirty_revision == before_imaging.dirty_revision + 1);
    } else {
        CHECK(t.f.state.imaging.common_dirty == before_imaging.common_dirty);
        CHECK(t.f.state.imaging.dirty_revision == before_imaging.dirty_revision);
    }
    done(&t.f);
}
static void imaging_param_cases(void)
{
    unsigned i;
    CHECK(CP_IMAGING_PARAM_COMMANDS >= 150 && CP_IMAGING_PARAM_SLOTS >= 250);
    /* Every generated command: zero pattern, sign-stressing pattern, and 4-byte aligned size. */
    for (i = 0; i < CP_IMAGING_PARAM_COMMANDS; i++) {
        const struct cp_imaging_param_entry *e = &cp_imaging_param_entries[i];
        unsigned align = (e->needed + 3u) / 4u * 4u;
        CHECK(cp_imaging_param_lookup(e->command) == e);
        CHECK(e->count >= 1 && e->count <= CP_IMAGING_PARAM_MAX_FIELDS);
        param_one(i, 0x00, 0);
        param_one(i, 0x80, 0);
        if (align != e->needed) param_one(i, 0xf7, align - e->needed);
    }
    /* Lookup must not alias unrelated commands, and the excluded dedicated ones stay out. */
    CHECK(!cp_imaging_param_lookup(0x401c) && !cp_imaging_param_lookup(0x4022) &&
          !cp_imaging_param_lookup(0x4023) && !cp_imaging_param_lookup(0x40b8) &&
          !cp_imaging_param_lookup(0x402a) && !cp_imaging_param_lookup(0x40af));
    CHECK(!cp_imaging_param_lookup(0x40e0) && !cp_imaging_param_lookup(0xffff));
    /* Size gate: one byte short or clearly long is refused and keeps the caller's packet. */
    for (i = 0; i < 3; i++) {
        const struct cp_imaging_param_entry *e = &cp_imaging_param_entries[i * 37];
        struct imaging_fixture t; imaging_init(&t, 1);
        struct cp_imaging_params before = t.f.state.params;
        void *body = message(&t.f, CP_IMAGING_QID, e->needed + 5u, CP_IMAGING_SOURCE);
        ((unsigned char *)body)[0] = 5; p16((unsigned char *)body + 2, e->command);
        CHECK(imaging_send(&t, 0, body) == CP_BAD && packet(&t.f, body)->alive);
        CHECK(!memcmp(&before, &t.f.state.params, sizeof(before)) && t.f.state.quarantined);
        done(&t.f);
    }
    /* Unlisted command keeps the shared imaging refusal path. */
    {
        struct imaging_fixture t; imaging_init(&t, 1);
        void *body = message(&t.f, CP_IMAGING_QID, 12, CP_IMAGING_SOURCE);
        ((unsigned char *)body)[0] = 5; p16((unsigned char *)body + 2, 0x40e0);
        CHECK(imaging_send(&t, 0, body) == CP_BAD && packet(&t.f, body)->alive);
        CHECK(t.f.state.last.request_owner == CP_OWNER_CALLER);
        done(&t.f);
    }
    /* Interrupted transaction restores every touched slot and the revision. */
    {
        const struct cp_imaging_param_entry *e = &cp_imaging_param_entries[7];
        struct imaging_fixture t; imaging_init(&t, 1);
        struct cp_imaging_params before = t.f.state.params;
        t.interrupt_at = 2;
        void *body = message(&t.f, CP_IMAGING_QID, e->needed, CP_IMAGING_SOURCE);
        ((unsigned char *)body)[0] = 5; p16((unsigned char *)body + 2, e->command);
        for (unsigned b = 8; b < e->needed; b++) ((unsigned char *)body)[b] = (unsigned char)(b * 11u);
        CHECK(imaging_send(&t, 0, body) != 0 && t.f.state.quarantined);
        CHECK(!memcmp(&before, &t.f.state.params, sizeof(before)));
        CHECK(t.f.state.last.request_owner == CP_OWNER_CALLER && packet(&t.f, body)->alive);
        done(&t.f);
    }
    /* Values are per slot: a second command writing a different slot leaves the first alone. */
    {
        struct imaging_fixture t; imaging_init(&t, 1);
        const struct cp_imaging_param_entry *a = &cp_imaging_param_entries[0];
        const struct cp_imaging_param_entry *b = &cp_imaging_param_entries[CP_IMAGING_PARAM_COMMANDS - 1];
        void *pa = message(&t.f, CP_IMAGING_QID, a->needed, CP_IMAGING_SOURCE);
        ((unsigned char *)pa)[0] = 5; p16((unsigned char *)pa + 2, a->command);
        for (unsigned k = 8; k < a->needed; k++) ((unsigned char *)pa)[k] = 0x5a;
        CHECK(!imaging_send(&t, 0, pa));
        cp_u32 first = t.f.state.params.value[cp_imaging_param_fields(a)[0].slot];
        if (cp_imaging_param_fields(a)[0].slot != cp_imaging_param_fields(b)[0].slot) {
            void *pb = message(&t.f, CP_IMAGING_QID, b->needed, CP_IMAGING_SOURCE);
            ((unsigned char *)pb)[0] = 5; p16((unsigned char *)pb + 2, b->command);
            for (unsigned k = 8; k < b->needed; k++) ((unsigned char *)pb)[k] = 0xa5;
            CHECK(!imaging_send(&t, 0, pb));
            CHECK(t.f.state.params.value[cp_imaging_param_fields(a)[0].slot] == first);
        }
        done(&t.f);
    }
}
