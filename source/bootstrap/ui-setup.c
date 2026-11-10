/* M5-only local functional data resource. Original AP retains all screen decisions. */
#include "ui-setup.h"

static const m5_setup_u32 ids[3] = {
    A7M5_UI_SETUP_REQUEST, A7M5_UI_SETUP_MIRROR, A7M5_UI_SETUP_GUIDE
};

static m5_setup_u16 get16(const m5_setup_u8 *p)
{
    return (m5_setup_u16)((unsigned)p[0] | ((unsigned)p[1] << 8));
}

static int signed16(const m5_setup_u8 *p)
{
    unsigned v = get16(p);
    return v >= 32768U ? (int)v - 65536 : (int)v;
}

static void put16(m5_setup_u8 *p, unsigned v)
{
    p[0] = (m5_setup_u8)v;
    p[1] = (m5_setup_u8)(v >> 8);
}

static void copy(m5_setup_u8 *dst, const m5_setup_u8 *src, size_t count)
{
    size_t i;
    for (i = 0; i < count; ++i) dst[i] = src[i];
}

static int field_index(m5_setup_u32 id)
{
    int i;
    for (i = 0; i < 3; ++i) if (ids[i] == id) return i;
    return -1;
}

static int same_text(const char *p, const char *expected)
{
    if (!p) return 0;
    while (*p && *p == *expected) { ++p; ++expected; }
    return *p == *expected;
}

static int bound(const struct m5_ui_setup *s, m5_setup_u64 generation)
{
    return s && s->initialized && generation && s->generation == generation;
}

static unsigned days(unsigned year, unsigned month)
{
    static const m5_setup_u8 lengths[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
    return (unsigned)lengths[month - 1] + (month == 2 && year % 4 == 0 &&
                                         (year % 100 != 0 || year % 400 == 0) ? 1U : 0U);
}

static int valid_zone(const m5_setup_u8 *z)
{
    return z && signed16(z) >= -1440 && signed16(z) <= 1440 &&
           signed16(z + 2) >= -1440 && signed16(z + 2) <= 1440 &&
           get16(z + 4) == 0 && get16(z + 6) == 0;
}

static int date_ms(const m5_setup_u8 *d, m5_setup_s64 *ms)
{
    unsigned y, m, year;
    m5_setup_s64 total = 0;
    if (!d || d[7] || d[10] || d[11] || d[13] || d[14] || d[15] || d[12] > 3)
        return 0;
    if (d[12] >= 2) {
        unsigned i;
        for (i = 0; i < 12; ++i) if (d[i]) return 0;
        *ms = 0;
        return 1;
    }
    year = get16(d);
    /* shortcut: functional dates1970..2037, extend only with M5 range evidence. */
    if (year < 1970 || year > 2037 || d[2] < 1 || d[2] > 12 ||
        d[3] < 1 || d[3] > days(year, d[2]) || d[4] > 23 ||
        d[5] > 59 || d[6] > 59 || get16(d + 8) > 999) return 0;
    for (y = 1970; y < year; ++y) total += 365 + (days(y, 2) == 29);
    for (m = 1; m < d[2]; ++m) total += days(year, m);
    *ms = (((total + d[3] - 1) * 24 + d[4]) * 60 + d[5]) * 60000 +
          d[6] * 1000 + get16(d + 8);
    return 1;
}

static int from_ms(m5_setup_s64 ms, m5_setup_u8 *out)
{
    unsigned y = 1970, m = 1, i;
    m5_setup_s64 count;
    if (ms < 0 || ms >= 2145916800000LL) return 0; /* 2038-01-01, exclusive. */
    for (i = 0; i < 16; ++i) out[i] = 0;
    put16(out + 8, (unsigned)(ms % 1000));
    ms /= 1000;
    out[6] = (m5_setup_u8)(ms % 60); ms /= 60;
    out[5] = (m5_setup_u8)(ms % 60); ms /= 60;
    out[4] = (m5_setup_u8)(ms % 24); count = ms / 24;
    while (count >= (m5_setup_s64)(365 + (days(y, 2) == 29))) {
        count -= 365 + (days(y, 2) == 29); ++y;
    }
    while (count >= (m5_setup_s64)days(y, m)) { count -= days(y, m); ++m; }
    put16(out, y); out[2] = (m5_setup_u8)m; out[3] = (m5_setup_u8)(count + 1);
    return 1;
}

static m5_setup_s64 offset_ms(const m5_setup_u8 *zone)
{
    return (m5_setup_s64)(signed16(zone) + signed16(zone + 2)) * 60000;
}

int a7m5_ui_setup_init(struct m5_ui_setup *s, const char *profile,
                     m5_setup_u64 generation, const m5_setup_u8 fields[3],
                     const m5_setup_u8 date[16], const m5_setup_u8 zone[8],
                     int (*monotonic_ns)(void *, m5_setup_u64 *), void *context)
{
    struct m5_ui_setup next;
    volatile m5_setup_u8 *storage;
    size_t i;
    m5_setup_s64 ms;
    if (!s || !same_text(profile, A7M5_UI_SETUP_PROFILE) || !generation || !fields ||
        fields[0] > 1 || fields[1] > 1 || fields[2] > 1 || !monotonic_ns ||
        !valid_zone(zone) || !date_ms(date, &ms)) return M5_SETUP_INVALID;
    if (s->initialized) {
        return bound(s, generation) && s->monotonic_ns == monotonic_ns &&
               s->clock_context == context ? M5_SETUP_OK : M5_SETUP_GENERATION;
    }
    /* Keep the enlarged state freestanding; GCC otherwise emits libc calls. */
    storage=(volatile m5_setup_u8 *)&next;
    for (i=0;i<sizeof(next);i++) storage[i]=0;
    if (monotonic_ns(context, &next.anchor_ns)) return M5_SETUP_IO;
    next.last_ns = next.anchor_ns;
    next.generation = generation;
    next.monotonic_ns = monotonic_ns;
    next.clock_context = context;
    copy(next.fields, fields, 3); copy(next.date, date, 16); copy(next.zone, zone, 8);
    next.utc_ms = ms - (date[12] == 0 ? offset_ms(zone) : 0);
    if (date[12] < 2) {
        m5_setup_u8 check[16];
        if (!from_ms(next.utc_ms, check) || !from_ms(next.utc_ms + offset_ms(zone), check))
            return M5_SETUP_INVALID;
    }
    next.initialized = 1;
    storage=(volatile m5_setup_u8 *)s;
    for (i=0;i<sizeof(next);i++) storage[i]=((const m5_setup_u8 *)&next)[i];
    return M5_SETUP_OK;
}

int a7m5_ui_setup_size(m5_setup_u32 id)
{
    return field_index(id) < 0 ? M5_SETUP_UNSUPPORTED : 1;
}

int a7m5_ui_setup_locale_init(struct m5_ui_setup *s, const char *profile,
                            m5_setup_u64 generation, unsigned summer_name)
{
    unsigned enabled, i;
    if (same_text(profile, A7M5_UI_SETUP_LOCALE_ENGLISH)) enabled = 1;
    else if (same_text(profile, A7M5_UI_SETUP_LOCALE_DISABLED)) enabled = 0;
    else return M5_SETUP_INVALID;
    if (!bound(s, generation)) return M5_SETUP_GENERATION;
    if (enabled && summer_name != 1 && summer_name != 2) return M5_SETUP_INVALID;
    if (s->locale_initialized)
        return s->locale_enabled == enabled && (!enabled || s->locale[37] == summer_name)
               ? M5_SETUP_OK : M5_SETUP_GENERATION;
    if (enabled) {
        for (i = 0; i < A7M5_UI_SETUP_DESTINATIONS; ++i) s->locale[i] = i == 0 ? 1 : 2;
        s->locale[36] = A7M5_UI_SETUP_ENGLISH;
        s->locale[37] = (m5_setup_u8)summer_name;
    }
    s->locale_enabled = enabled;
    s->locale_initialized = 1;
    return M5_SETUP_OK;
}

int a7m5_ui_setup_media_init(struct m5_ui_setup *s, const char *profile,
                           m5_setup_u64 generation)
{
    /* Two virtual software endpoints, roles Slot0/Slot1 plus simulate. Neither
     * has physical connections; c4/c5/tails are explicit non-factory raw data. */
    static const m5_setup_u8 config[128] = {
        0x01,0x00,0x4d,0x7f,0x00,0xe1,0,0,0,0,0,0,1,0,0,0x80,
        0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
        0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
        0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
        0x02,0x00,0x4d,0x7f,0x00,0xe1,0,0,0,0,0,0,2,0,0,0x80,
        0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
        0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
        0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0
    };
    unsigned enabled,empty=same_text(profile,A7M5_UI_SETUP_MEDIA_EMPTY) ? 1U:0U;
    if (empty || same_text(profile,A7M5_UI_SETUP_MEDIA_SIMULATED)) enabled=1;
    else if (same_text(profile,A7M5_UI_SETUP_MEDIA_DISABLED)) enabled=0;
    else return M5_SETUP_INVALID;
    if (!bound(s,generation)) return M5_SETUP_GENERATION;
    if (s->media_initialized)
        return s->media_enabled==enabled && s->media_empty==empty ? M5_SETUP_OK:M5_SETUP_GENERATION;
    if (enabled) copy(s->media_config,config,sizeof(config));
    if (empty) {
        s->media_config[4]=0; s->media_config[5]=0xdf;
        s->media_config[64+4]=0x10; s->media_config[64+5]=0xdf;
        s->media_config[19]=4; s->media_config[64+19]=8;
    }
    s->media_empty=empty;
    s->media_enabled=enabled;
    s->media_initialized=1;
    return M5_SETUP_OK;
}

int a7m5_ui_setup_object_size(const struct m5_ui_setup *s, m5_setup_u64 generation,
                             m5_setup_u32 id)
{
    if (!bound(s, generation)) return M5_SETUP_GENERATION;
    if (field_index(id) >= 0) return 1;
    if (s->media_initialized && s->media_enabled && m5_setup_media_index(id)>=0) return 1;
    return s->locale_initialized && s->locale_enabled && m5_setup_locale_index(id) >= 0
           ? 1 : M5_SETUP_UNSUPPORTED;
}

/* Refuse caller buffers inside authority storage, including revision and clock data. */
static int aliases_state(const struct m5_ui_setup *s, const void *p)
{
    unsigned long address = (unsigned long)p, base = (unsigned long)s;
    return address >= base && address - base < sizeof(*s);
}

int a7m5_ui_setup_read(struct m5_ui_setup *s, m5_setup_u64 generation,
                     m5_setup_u32 id, void *out, size_t bytes)
{
    int i = field_index(id), rc = a7m5_ui_setup_object_size(s, generation, id);
    if (rc != 1) return rc;
    if (!out || bytes != 1 || aliases_state(s, out)) return M5_SETUP_INVALID;
    if (s->media_initialized && s->media_enabled && m5_setup_media_index(id)>=0) {
        int index=m5_setup_media_index(id);
        m5_setup_u8 value=0;
        if (index<(int)sizeof(s->media_config)) value=s->media_config[index];
        /* Slots2..15 are explicitly unconfigured zero records, not NoCard. */
        else if (id==0x00cf0404U || id==0x00cf0408U || id==0x00cf040aU || id==0x010d006cU) value=1;
        else if (id==0x010d0085U || id==0x0115005bU) value=2;
        *(m5_setup_u8 *)out=value;
    } else *(m5_setup_u8 *)out = i >= 0 ? s->fields[i] : s->locale[m5_setup_locale_index(id)];
    return 1;
}

int a7m5_ui_setup_media_chunk(struct m5_ui_setup *s,m5_setup_u64 generation,
                            m5_setup_u32 first_id,void *out,size_t bytes)
{
    m5_setup_u8 data[32];
    unsigned long address=(unsigned long)out,base=(unsigned long)s;
    unsigned i;
    int rc;
    if (!bound(s,generation)) return M5_SETUP_GENERATION;
    if (!s->media_initialized || !s->media_enabled) return M5_SETUP_UNSUPPORTED;
    if (!out || bytes!=sizeof(data) || first_id<A7M5_UI_SETUP_MEDIA_BASE ||
        first_id-A7M5_UI_SETUP_MEDIA_BASE>1024U-sizeof(data) ||
        (first_id-A7M5_UI_SETUP_MEDIA_BASE)%sizeof(data) ||
        (address>=base ? address-base<sizeof(*s):base-address<sizeof(data)))
        return M5_SETUP_INVALID;
    for (i=0;i<sizeof(data);i++) {
        rc=a7m5_ui_setup_read(s,generation,first_id+i,data+i,1);
        if (rc!=1) return rc;
    }
    copy(out,data,sizeof(data));
    return sizeof(data);
}

int a7m5_ui_setup_write(struct m5_ui_setup *s, m5_setup_u64 generation,
                      m5_setup_u32 id, const void *input, size_t bytes)
{
    int i = field_index(id), rc = a7m5_ui_setup_object_size(s, generation, id);
    m5_setup_u8 value;
    if (rc != 1) return rc;
    if (!input || bytes != 1 || aliases_state(s, input)) return M5_SETUP_INVALID;
    if (i < 0 && id != A7M5_UI_SETUP_LANGUAGE) return M5_SETUP_UNSUPPORTED;
    value = *(const m5_setup_u8 *)input;
    if (i >= 0 ? value > 1 : value != A7M5_UI_SETUP_ENGLISH) return M5_SETUP_INVALID;
    if (s->revision == ~(m5_setup_u64)0) return M5_SETUP_INVALID;
    if (i >= 0) s->fields[i] = value;
    else s->locale[36] = value;
    ++s->revision;
    return 1;
}

int a7m5_ui_setup_date(struct m5_ui_setup *s, m5_setup_u64 generation,
                     m5_setup_u32 qid, void *message, size_t bytes)
{
    m5_setup_u8 *wire = message, date[16], zone[8];
    m5_setup_u64 now;
    m5_setup_s64 ms;
    unsigned op, reason, kind;
    if (!bound(s, generation)) return M5_SETUP_GENERATION;
    if (qid != A7M5_UI_SETUP_DATE_QID) return M5_SETUP_UNSUPPORTED;
    if (!wire || bytes != A7M5_UI_SETUP_DATE_BYTES || wire[0] != 48 ||
        wire[1] || wire[2] || wire[3]) return M5_SETUP_INVALID;
    op = get16(wire + 16);
    if (op != 0 && op != 2) return M5_SETUP_UNSUPPORTED;
    if (op == 0) {
        reason = get16(wire + 44);
        if (reason != 1 && reason != 2) return M5_SETUP_UNSUPPORTED;
        kind = wire[32];
        if (kind == 3) return M5_SETUP_UNSUPPORTED; /* Timezone-only path not modeled. */
        if (!date_ms(wire + 20, &ms)) return M5_SETUP_INVALID;
        if (get16(wire + 40) == 1) copy(zone, s->zone, 8);
        else {
            copy(zone, wire + 36, 8);
            if (get16(zone) == 32767) copy(zone, s->zone, 2);
            if (get16(zone + 2) == 32767) copy(zone + 2, s->zone + 2, 2);
            if (!valid_zone(zone)) return M5_SETUP_INVALID;
        }
        ms -= kind == 0 ? offset_ms(zone) : 0;
        if (kind < 2 && (!from_ms(ms, date) || !from_ms(ms + offset_ms(zone), date)))
            return M5_SETUP_INVALID;
    }
    if (s->monotonic_ns(s->clock_context, &now) || now < s->last_ns)
        return M5_SETUP_IO;
    if (op == 2) {
        copy(date, s->date, 16);
        if (date[12] < 2) {
            m5_setup_u64 elapsed_ms = (now - s->anchor_ns) / 1000000;
            if (elapsed_ms > 2145916800000ULL ||
                !from_ms(s->utc_ms + (m5_setup_s64)elapsed_ms + offset_ms(s->zone), date))
                return M5_SETUP_INVALID;
        }
        copy(wire + 20, date, 16); copy(wire + 36, s->zone, 8);
    } else {
        copy(s->date, wire + 20, 16); copy(s->zone, zone, 8);
        s->utc_ms = ms;
        s->anchor_ns = now;
        ++s->revision;
    }
    s->last_ns = now;
    put16(wire + 18, 0);
    return M5_SETUP_OK;
}

int a7m5_ui_setup_date_payload(struct m5_ui_setup *s, m5_setup_u64 generation,
                             m5_setup_u32 qid, void *payload, size_t bytes)
{
    m5_setup_u8 envelope[A7M5_UI_SETUP_DATE_BYTES] = {48};
    int rc;
    if (!payload || bytes != A7M5_UI_SETUP_DATE_PAYLOAD_BYTES) return M5_SETUP_INVALID;
    copy(envelope + 16, payload, bytes);
    rc = a7m5_ui_setup_date(s, generation, qid, envelope, sizeof(envelope));
    if (rc == M5_SETUP_OK) copy(payload, envelope + 16, bytes);
    return rc;
}

static int valid_io(const struct m5_setup_backup_io *io)
{
    return io && io->generation && io->size && io->read && io->write;
}

static int write_read(const struct m5_setup_backup_io *io, unsigned i, m5_setup_u8 value)
{
    m5_setup_u8 actual = 255;
    int written = io->write(io->context, ids[i], &value, 1);
    int read = io->read(io->context, ids[i], &actual, 1);
    return written == 1 && read == 1 && actual == value;
}

int a7m5_ui_setup_restore(const struct m5_setup_backup_io *io, struct m5_setup_undo *undo)
{
    unsigned i;
    int ok = 1;
    if (!valid_io(io) || !undo || undo->valid != 1) return M5_SETUP_INVALID;
    if (io->generation != undo->generation) return M5_SETUP_GENERATION;
    for (i = 0; i < 3; ++i)
        if (undo->fields[i] > 1 || io->size(io->context, ids[i]) != 1)
            return M5_SETUP_INVALID;
    for (i = 0; i < 3; ++i) if (!write_read(io, i, undo->fields[i])) ok = 0;
    if (!ok) return M5_SETUP_ROLLBACK;
    undo->valid = 0;
    return M5_SETUP_OK;
}

int a7m5_ui_setup_complete(const struct m5_setup_backup_io *io, struct m5_setup_undo *undo)
{
    static const m5_setup_u8 done[3] = {0,0,1};
    struct m5_setup_undo before = {0};
    unsigned i;
    if (!valid_io(io) || !undo || undo->valid) return M5_SETUP_INVALID;
    before.generation = io->generation;
    for (i = 0; i < 3; ++i) {
        if (io->size(io->context, ids[i]) != 1 ||
            io->read(io->context, ids[i], before.fields + i, 1) != 1 || before.fields[i] > 1)
            return M5_SETUP_INVALID;
    }
    before.valid = 1;
    *undo = before;
    for (i = 0; i < 3; ++i) if (!write_read(io, i, done[i])) {
        return a7m5_ui_setup_restore(io, undo) == M5_SETUP_OK ? M5_SETUP_IO : M5_SETUP_ROLLBACK;
    }
    return M5_SETUP_OK;
}
