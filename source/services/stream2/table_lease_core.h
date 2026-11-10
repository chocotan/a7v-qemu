/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef M5_STREAM2_TABLE_LEASE_CORE_H
#define M5_STREAM2_TABLE_LEASE_CORE_H
#include "core.h"
#include "table_lease.h"
#define S2_CAP_VIEW_BYTES ((S2_CAP_TABLE_BYTES + S2_PAGE - 1) & ~(S2_PAGE - 1))

/* Internal platform seam: tests use real shared memfd pages; kernel uses reserved DDR vmap. */
struct s2_cap_ops {
    void *context;
    int (*get)(void *context);
    void (*put)(void *context);
    /* A non-NULL view transfers cleanup responsibility, including on map failure. */
    int (*map)(void *context, u64 physical, void **view);
    void (*unmap)(void *context, void *view);
};
struct s2_cap_state {
    struct s2_config config;
    struct s2_cap_lease lease;
    u64 last_generation;
    void *view;
    int ready, published;
};
/* Adapter serializes every operation, including init/stop and backend callbacks. */
int s2_cap_start(struct s2_cap_state *state, const struct s2_config *config);
int s2_cap_claim(struct s2_cap_state *state, const struct s2_cap_ops *ops,
                 u64 table_offset, struct s2_cap_lease *out);
int s2_cap_read(struct s2_cap_state *state, const struct s2_cap_lease *lease,
                u64 offset, void *out, size_t bytes);
int s2_cap_write(struct s2_cap_state *state, const struct s2_cap_lease *lease,
                 u64 offset, const void *in, size_t bytes);
int s2_cap_publish(struct s2_cap_state *state, const struct s2_cap_lease *lease);
int s2_cap_release(struct s2_cap_state *state, const struct s2_cap_ops *ops,
                   const struct s2_cap_lease *lease);
int s2_cap_stop(struct s2_cap_state *state);
#ifdef __KERNEL__
int s2_cap_service_start(const struct s2_config *config);
int s2_cap_service_stop(void);
#endif
#endif
