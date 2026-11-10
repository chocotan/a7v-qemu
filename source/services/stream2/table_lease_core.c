// SPDX-License-Identifier: GPL-2.0-only
#include "table_lease_core.h"

int s2_cap_start(struct s2_cap_state *state, const struct s2_config *config)
{
    int rc;
    if (!state) return -EINVAL;
    if (state->ready || state->view) return -EBUSY;
    rc = s2_config_valid(config);
    if (rc) return rc;
    state->config = *config;
    state->ready = 1;
    return 0;
}
static int ops_valid(const struct s2_cap_ops *ops)
{
    return ops && ops->get && ops->put && ops->map && ops->unmap;
}
int s2_cap_claim(struct s2_cap_state *state, const struct s2_cap_ops *ops,
                 u64 table_offset, struct s2_cap_lease *out)
{
    struct s2_cap_lease next;
    void *view = NULL;
    int rc;
    if (!state || !out || !ops_valid(ops)) return -EINVAL;
    if (!state->ready) return -ENODEV;
    if (state->view) return -EBUSY;
    if (table_offset % S2_PAGE) return -EINVAL;
    if (table_offset > state->config.logical_size ||
        S2_CAP_TABLE_BYTES > state->config.logical_size - table_offset ||
        table_offset > ~(u64)0 - state->config.logical_alias ||
        table_offset > ~(u64)0 - state->config.backing[2].base) return -ERANGE;
    if (state->last_generation == ~(u64)0) return -EOVERFLOW;
    next = (struct s2_cap_lease){state->last_generation + 1,
        state->config.logical_alias + table_offset,
        state->config.backing[2].base + table_offset, S2_CAP_TABLE_BYTES};
    rc = ops->get(ops->context);
    if (rc) return rc;
    rc = ops->map(ops->context, next.physical, &view);
    if (rc || !view) {
        if (view) ops->unmap(ops->context, view);
        ops->put(ops->context);
        return rc ? rc : -EIO;
    }
    state->view = view;
    state->lease = next;
    state->last_generation = next.generation;
    state->published = 0;
    *out = next;
    return 0;
}
static int matches(struct s2_cap_state *state, const struct s2_cap_lease *lease)
{
    struct s2_cap_lease supplied;
    if (!state || !lease) return -EINVAL;
    if (!state->ready) return -ENODEV;
    supplied = *lease;
    if (!state->view || !supplied.generation || supplied.generation != state->lease.generation ||
        supplied.logical != state->lease.logical || supplied.physical != state->lease.physical ||
        supplied.bytes != state->lease.bytes) return -ESTALE;
    return 0;
}
static int access_valid(struct s2_cap_state *state, const struct s2_cap_lease *lease,
                         u64 offset, const void *buffer, size_t bytes)
{
    int rc = matches(state, lease);
    if (rc) return rc;
    if (!buffer || !bytes) return -EINVAL;
    if (offset > S2_CAP_TABLE_BYTES || bytes > S2_CAP_TABLE_BYTES - offset) return -ERANGE;
    return 0;
}
int s2_cap_read(struct s2_cap_state *state, const struct s2_cap_lease *lease,
                u64 offset, void *out, size_t bytes)
{
    int rc = access_valid(state, lease, offset, out, bytes);
    if (rc) return rc;
    memcpy(out, (const unsigned char *)state->view + (size_t)offset, bytes);
    return 0;
}
int s2_cap_write(struct s2_cap_state *state, const struct s2_cap_lease *lease,
                 u64 offset, const void *in, size_t bytes)
{
    int rc = access_valid(state, lease, offset, in, bytes);
    if (rc) return rc;
    memcpy((unsigned char *)state->view + (size_t)offset, in, bytes);
    return 0;
}
int s2_cap_publish(struct s2_cap_state *state, const struct s2_cap_lease *lease)
{
    int rc = matches(state, lease);
    if (rc) return rc;
    if (state->published) return -EALREADY;
    state->published = 1;
    return 0;
}
int s2_cap_release(struct s2_cap_state *state, const struct s2_cap_ops *ops,
                   const struct s2_cap_lease *lease)
{
    int rc = matches(state, lease);
    if (rc) return rc;
    if (!ops_valid(ops)) return -EINVAL;
    if (state->published) return -EBUSY;
    ops->unmap(ops->context, state->view);
    state->view = NULL;
    memset(&state->lease, 0, sizeof(state->lease));
    ops->put(ops->context);
    return 0;
}
int s2_cap_stop(struct s2_cap_state *state)
{
    if (!state || !state->ready) return -ENODEV;
    if (state->view) return -EBUSY;
    state->ready = 0;
    return 0;
}
