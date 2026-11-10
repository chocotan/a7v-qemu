// SPDX-License-Identifier: GPL-2.0-only
#include "core.h"

int s2_model_matches(const void *data, int bytes)
{
    return data && bytes == (int)sizeof(S2_UI_MODEL) &&
        !memcmp(data, S2_UI_MODEL, sizeof(S2_UI_MODEL));
}
static int span_valid(struct s2_span span)
{
    return span.base && span.length && !(span.base % S2_PAGE) &&
        !(span.length % S2_PAGE) && span.base <= ~(s2_u64)0 - span.length;
}
int s2_config_valid(const struct s2_config *config)
{
    unsigned i;
    if (!config) return -EINVAL;
    for (i = 0; i < 3; i++) if (!span_valid(config->backing[i])) return -ERANGE;
    if (config->backing[0].base != 0x2f2000000ULL ||
        config->backing[1].base != 0x2f2010000ULL ||
        config->backing[2].base != 0x250000000ULL ||
        config->backing[2].length != 0x20000000ULL ||
        config->logical_alias != 0x640000000ULL || config->logical_size != 0x20000000ULL)
        return -ERANGE;
    /* Fixed bases: explicit lengths stop at the next typed or original reserved span. */
    if (config->backing[0].length > 0x10000ULL ||
        config->backing[1].length > 0x2ff000000ULL - config->backing[1].base) return -ERANGE;
    return 0;
}
static size_t hex_value(char *out, s2_u64 value)
{
    static const char digits[] = "0123456789abcdef";
    char reversed[16];
    size_t n = 0, i;
    do { reversed[n++] = digits[value & 15U]; value >>= 4; } while (value);
    out[0] = '0'; out[1] = 'x';
    for (i = 0; i < n; i++) out[2 + i] = reversed[n - 1 - i];
    return n + 2;
}
static int space(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}
static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
static int parse_hex(const char *text, size_t bytes, size_t *at, s2_u64 *value)
{
    size_t start;
    *value = 0;
    if (bytes - *at < 3 || text[*at] != '0' || text[*at + 1] != 'x') return -EINVAL;
    *at += 2; start = *at;
    while (*at < bytes) {
        int digit = hex_digit(text[*at]);
        if (digit < 0) break;
        if (*value > (~(s2_u64)0 - (unsigned)digit) / 16) return -EOVERFLOW;
        *value = *value * 16 + (unsigned)digit; (*at)++;
    }
    return *at != start ? 0 : -EINVAL;
}
int s2_reservations_valid(const struct s2_config *config, const char *text, size_t bytes)
{
    char tokens[3][64];
    size_t sizes[3], at = 0;
    unsigned seen[3] = {0}, i, count = 0;
    if (s2_config_valid(config) || !text || !bytes || memchr(text, 0, bytes)) return -EINVAL;
    for (i = 0; i < 3; i++) {
        size_t n = 7;
        memcpy(tokens[i], "memrsv=", n);
        n += hex_value(tokens[i] + n, config->backing[i].length);
        tokens[i][n++] = '@';
        n += hex_value(tokens[i] + n, config->backing[i].base);
        memcpy(tokens[i] + n, ":uc", 3); sizes[i] = n + 3;
    }
    while (at < bytes) {
        struct s2_span span;
        size_t start, n, cursor;
        int match = -1, rc;
        while (at < bytes && space(text[at])) at++;
        start = at;
        while (at < bytes && !space(text[at])) at++;
        n = at - start;
        if (n < 7 || memcmp(text + start, "memrsv=", 7)) continue;
        if (++count > 32) return -E2BIG;
        cursor = 7;
        rc = parse_hex(text + start, n, &cursor, &span.length);
        if (rc) return rc;
        if (cursor == n || text[start + cursor++] != '@') return -EINVAL;
        rc = parse_hex(text + start, n, &cursor, &span.base);
        if (rc) return rc;
        if (!span_valid(span)) return -EINVAL;
        if (cursor != n && !(n - cursor == 3 &&
            (!memcmp(text + start + cursor, ":uc", 3) ||
             !memcmp(text + start + cursor, ":ex", 3)))) return -EINVAL;
        for (i = 0; i < 3; i++)
            if (n == sizes[i] && !memcmp(text + start, tokens[i], n)) match = (int)i;
        for (i = 0; i < 3; i++)
            if (span.base < config->backing[i].base + config->backing[i].length &&
                config->backing[i].base < span.base + span.length && match != (int)i) return -EPERM;
        if (match >= 0 && ++seen[match] != 1) return -EPERM;
    }
    for (i = 0; i < 3; i++) if (seen[i] != 1) return -EPERM;
    return 0;
}
static int actor_valid(const struct s2_actor *actor)
{
    return actor && actor->tgid && actor->leader_cookie && actor->mm_cookie;
}
int s2_actor_matches(const struct s2_actor *saved, const struct s2_actor *live)
{
    return actor_valid(saved) && actor_valid(live) && saved->tgid == live->tgid &&
        saved->start_time_ns == live->start_time_ns &&
        saved->start_boottime_ns == live->start_boottime_ns &&
        saved->self_exec_id == live->self_exec_id &&
        saved->leader_cookie == live->leader_cookie && saved->mm_cookie == live->mm_cookie;
}
int s2_open(struct s2_fd *state, const struct s2_actor *actor)
{
    if (!state || !actor_valid(actor)) return -EINVAL;
    if (state->active || state->vmas) return -EBUSY;
    memset(state, 0, sizeof(*state));
    state->owner = *actor; state->active = 1;
    return 0;
}
static int owns(const struct s2_fd *state, const struct s2_actor *actor)
{
    if (!state || !state->active) return -EBADF;
    return s2_actor_matches(&state->owner, actor) ? 0 : -EPERM;
}
static s2_u64 le64(const unsigned char *p)
{
    s2_u64 value = 0;
    unsigned i;
    for (i = 0; i < 8; i++) value |= (s2_u64)p[i] << (8 * i);
    return value;
}
static int translate(const struct s2_config *config, struct s2_span logical,
                     struct s2_span *backing)
{
    unsigned i;
    if (!span_valid(logical)) return -EINVAL;
    for (i = 0; i < 3; i++) {
        s2_u64 base = i == 2 ? config->logical_alias : config->backing[i].base;
        if (logical.base >= base && logical.length <= config->backing[i].length &&
            logical.base - base <= config->backing[i].length - logical.length) {
            backing->base = config->backing[i].base + (logical.base - base);
            backing->length = logical.length;
            return 0;
        }
    }
    return -ERANGE;
}
int s2_ioctl(struct s2_fd *state, const struct s2_config *config, const struct s2_actor *actor,
             unsigned command, const void *table, size_t bytes)
{
    struct s2_plan next = {0};
    const unsigned char *raw = table;
    size_t at;
    int rc = owns(state, actor);
    if (rc) return rc;
    if (command != S2_SET_PHYS_TBL) return -ENOTTY;
    if (s2_config_valid(config)) return -EINVAL;
    if (state->pending.count) return -EBUSY;
    if (!table || bytes < S2_PAIR_BYTES || bytes % S2_PAIR_BYTES ||
        bytes > (S2_MAX_SEGMENTS + 1) * S2_PAIR_BYTES) return -EMSGSIZE;
    for (at = 0; at < bytes; at += S2_PAIR_BYTES) {
        struct s2_span logical = {le64(raw + at), le64(raw + at + 8)};
        if (!logical.base && !logical.length) {
            if (!next.count || at + S2_PAIR_BYTES != bytes) return -EINVAL;
            state->pending = next;
            return 0;
        }
        if (next.count == S2_MAX_SEGMENTS) return -E2BIG;
        rc = translate(config, logical, &next.backing[next.count]);
        if (rc) return rc;
        if (next.total > ~(s2_u64)0 - logical.length) return -EOVERFLOW;
        next.total += logical.length; next.count++;
    }
    return -EINVAL;
}
int s2_map_begin(struct s2_fd *state, const struct s2_actor *actor, s2_u64 length,
                 s2_u64 offset, unsigned prot, unsigned flags, struct s2_plan *plan)
{
    struct s2_plan next;
    int rc = owns(state, actor);
    if (rc) return rc;
    if (!plan) return -EINVAL;
    if (!state->pending.count) return -ENODATA;
    next = state->pending;
    memset(&state->pending, 0, sizeof(state->pending));
    if (!length || length % S2_PAGE || length != next.total || offset ||
        prot != S2_PROT_RW || flags != S2_MAP_SHARED) return -EINVAL;
    *plan = next;
    return 0;
}
int s2_vma_get(struct s2_fd *state)
{
    if (!state || !state->active) return -EBADF;
    if (state->vmas == ~0UL) return -EOVERFLOW;
    state->vmas++;
    return 0;
}
int s2_vma_put(struct s2_fd *state)
{
    if (!state || !state->active || !state->vmas) return -EINVAL;
    state->vmas--;
    return 0;
}
int s2_close(struct s2_fd *state)
{
    if (!state || !state->active) return -EBADF;
    if (state->vmas) return -EBUSY;
    memset(state, 0, sizeof(*state));
    return 0;
}
