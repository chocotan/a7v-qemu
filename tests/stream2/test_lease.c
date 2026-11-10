// SPDX-License-Identifier: GPL-2.0-only
#define _GNU_SOURCE
#include "table_lease_core.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <sys/mman.h>
#include <unistd.h>

static const struct s2_config config = {
    {{0x2f2000000ULL,0x1000}, {0x2f2010000ULL,0x4000}, {0x250000000ULL,0x20000000}},
    0x640000000ULL,0x20000000
};
static unsigned checks, real_maps, real_unmaps, roundtrip_bytes, fault_rollbacks;
#define CHECK(x) do { assert(x); checks++; } while (0)
enum fault { NONE, GET_FAIL, MAP_FAIL, MAP_PARTIAL_FAIL, MAP_NULL_SUCCESS };
struct backing {
    int fd, refs;
    unsigned gets, puts, maps, unmaps;
    enum fault fault;
    void *live_view;
};
struct fixture {
    struct s2_cap_state state;
    struct backing backing;
    struct s2_cap_ops ops;
    unsigned char *observer;
    pthread_mutex_t lock;
};
static int host_get(void *context)
{
    struct backing *b = context;
    b->gets++;
    if (b->fault == GET_FAIL) return -ENODEV;
    assert(!b->refs); b->refs++;
    return 0;
}
static void host_put(void *context)
{
    struct backing *b = context;
    assert(b->refs == 1 && !b->live_view);
    b->refs--; b->puts++;
}
static int host_map(void *context, u64 physical, void **out)
{
    struct backing *b = context;
    void *view;
    assert(b->refs == 1 && !b->live_view);
    assert(physical >= config.backing[2].base &&
           physical - config.backing[2].base <= config.logical_size - S2_CAP_VIEW_BYTES);
    b->maps++;
    if (b->fault == MAP_FAIL) return -ENOMEM;
    if (b->fault == MAP_NULL_SUCCESS) return 0;
    view = mmap(NULL, S2_CAP_VIEW_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED,
                 b->fd, (off_t)(physical - config.backing[2].base));
    assert(view != MAP_FAILED);
    b->live_view = view; *out = view; real_maps++;
    return b->fault == MAP_PARTIAL_FAIL ? -EIO : 0;
}
static void host_unmap(void *context, void *view)
{
    struct backing *b = context;
    unsigned char residency;
    assert(b->refs == 1 && view == b->live_view);
    assert(!munmap(view, S2_CAP_VIEW_BYTES));
    errno = 0;
    assert(mincore(view, S2_PAGE, &residency) == -1 && errno == ENOMEM);
    b->live_view = NULL; b->unmaps++; real_unmaps++;
}
static void fixture_start(struct fixture *f)
{
    memset(f, 0, sizeof(*f));
    f->backing.fd = memfd_create("stream2-lease-host-ddr", MFD_CLOEXEC);
    CHECK(f->backing.fd >= 0);
    CHECK(!ftruncate(f->backing.fd, (off_t)config.logical_size));
    f->observer = mmap(NULL, config.logical_size, PROT_READ | PROT_WRITE,
                        MAP_SHARED, f->backing.fd, 0);
    CHECK(f->observer != MAP_FAILED);
    f->ops = (struct s2_cap_ops){&f->backing, host_get, host_put, host_map, host_unmap};
    CHECK(!pthread_mutex_init(&f->lock, NULL));
    CHECK(!s2_cap_start(&f->state, &config));
}
static void fixture_stop(struct fixture *f)
{
    CHECK(!f->backing.refs && !f->backing.live_view && !f->state.view);
    CHECK(!s2_cap_stop(&f->state));
    CHECK(!munmap(f->observer, config.logical_size));
    CHECK(!close(f->backing.fd));
    CHECK(!pthread_mutex_destroy(&f->lock));
}
static void reject_claim(struct fixture *f, u64 offset, int rc)
{
    struct s2_cap_lease out = {91,92,93,94}, before = out;
    struct s2_cap_state state = f->state;
    unsigned gets = f->backing.gets;
    CHECK(s2_cap_claim(&f->state, &f->ops, offset, &out) == rc);
    CHECK(!memcmp(&out, &before, sizeof(out)));
    CHECK(!memcmp(&state, &f->state, sizeof(state)));
    CHECK(f->backing.gets == gets);
}
static void faults_and_bounds(void)
{
    struct fixture f;
    struct s2_cap_state empty = {0};
    struct s2_cap_lease out = {1,2,3,4}, old;
    struct s2_config bad = config;
    unsigned i;
    unsigned char byte = 0x71;
    CHECK(sizeof(out) == 32 && S2_CAP_LEASE_VERSION == 1 && S2_CAP_TABLE_BYTES == 0x4014);
    bad.backing[2].base = UINT64_MAX;
    CHECK(s2_cap_start(&empty, &bad) == -ERANGE && !empty.ready);
    CHECK(s2_cap_start(NULL, &config) == -EINVAL);
    CHECK(s2_cap_stop(&empty) == -ENODEV);
    fixture_start(&f);
    CHECK(s2_cap_claim(&empty, &f.ops, 0, &out) == -ENODEV);
    CHECK(s2_cap_read(&empty, &out, 0, &byte, 1) == -ENODEV);
    CHECK(s2_cap_start(&f.state, &config) == -EBUSY);
    CHECK(s2_cap_claim(&f.state, &f.ops, 0, NULL) == -EINVAL);
    CHECK(s2_cap_claim(&f.state, NULL, 0, &out) == -EINVAL);
    reject_claim(&f, 1, -EINVAL);
    reject_claim(&f, config.logical_size, -ERANGE);
    reject_claim(&f, config.logical_size - 0x4000, -ERANGE);
    reject_claim(&f, UINT64_MAX & ~(S2_PAGE - 1), -ERANGE);
    reject_claim(&f, config.backing[2].base, -ERANGE);
    for (i = GET_FAIL; i <= MAP_NULL_SUCCESS; i++) {
        static const int errors[] = {0,-ENODEV,-ENOMEM,-EIO,-EIO};
        struct s2_cap_lease before = out;
        struct s2_cap_state state = f.state;
        unsigned prior_maps = f.backing.maps, prior_unmaps = f.backing.unmaps;
        f.backing.fault = (enum fault)i;
        CHECK(s2_cap_claim(&f.state, &f.ops, 0x27000, &out) == errors[i]);
        CHECK(!memcmp(&out, &before, sizeof(out)) && !memcmp(&state, &f.state, sizeof(state)));
        CHECK(!f.backing.refs && !f.backing.live_view);
        CHECK(f.backing.maps == prior_maps + (i != GET_FAIL));
        CHECK(f.backing.unmaps == prior_unmaps + (i == MAP_PARTIAL_FAIL));
        fault_rollbacks++;
    }
    f.backing.fault = NONE;
    CHECK(!s2_cap_claim(&f.state, &f.ops, config.logical_size - S2_CAP_VIEW_BYTES, &out));
    CHECK(out.logical == 0x65fffb000ULL && out.physical == 0x26fffb000ULL);
    old = out;
    CHECK(!s2_cap_release(&f.state, &f.ops, &out));
    CHECK(s2_cap_release(&f.state, &f.ops, &old) == -ESTALE);
    CHECK(!s2_cap_claim(&f.state, &f.ops, 0, &out));
    CHECK(out.generation == old.generation + 1 && out.logical == config.logical_alias);
    CHECK(!s2_cap_release(&f.state, &f.ops, &out));
    f.state.last_generation = UINT64_MAX - 1;
    CHECK(!s2_cap_claim(&f.state, &f.ops, 0, &out) && out.generation == UINT64_MAX);
    CHECK(!s2_cap_release(&f.state, &f.ops, &out));
    reject_claim(&f, 0, -EOVERFLOW);
    fixture_stop(&f);
}
static void real_data_and_generations(void)
{
    struct fixture f;
    struct s2_cap_lease lease, old, forged;
    unsigned char before[S2_CAP_VIEW_BYTES], payload[S2_CAP_TABLE_BYTES], readback[S2_CAP_TABLE_BYTES];
    const u64 offset = 0x27000;
    size_t i;
    fixture_start(&f);
    for (i = 0; i < sizeof(before); i++) before[i] = (unsigned char)(i * 13 + 37);
    memcpy(f.observer + offset, before, sizeof(before));
    CHECK(!s2_cap_claim(&f.state, &f.ops, offset, &lease));
    CHECK(lease.generation && lease.bytes == S2_CAP_TABLE_BYTES);
    CHECK(lease.logical == 0x640027000ULL && lease.physical == 0x250027000ULL);
    CHECK(!memcmp(f.observer + offset, before, sizeof(before)));
    CHECK(f.backing.refs == 1 && f.state.view == f.backing.live_view);
    reject_claim(&f, offset, -EBUSY);
    for (i = 0; i < sizeof(payload); i++) payload[i] = (unsigned char)(i * 7 + 19);
    CHECK(!s2_cap_write(&f.state, &lease, 0, payload, sizeof(payload)));
    CHECK(!memcmp(f.observer + offset, payload, sizeof(payload)));
    CHECK(!memcmp(f.observer + offset + sizeof(payload), before + sizeof(payload),
                  sizeof(before) - sizeof(payload)));
    CHECK(!s2_cap_read(&f.state, &lease, 0, readback, sizeof(readback)));
    CHECK(!memcmp(readback, payload, sizeof(payload)));
    roundtrip_bytes += sizeof(payload);
    f.observer[offset + S2_CAP_TABLE_BYTES - 1] ^= 0x5a;
    CHECK(!s2_cap_read(&f.state, &lease, S2_CAP_TABLE_BYTES - 1, readback, 1));
    CHECK(readback[0] == (unsigned char)(payload[S2_CAP_TABLE_BYTES - 1] ^ 0x5a));
    roundtrip_bytes++;
    CHECK(!s2_cap_write(&f.state, &lease, S2_CAP_TABLE_BYTES - 1, payload, 1));
    CHECK(f.observer[offset + S2_CAP_TABLE_BYTES - 1] == payload[0]);
    roundtrip_bytes++;
    for (i = 0; i < 4; i++) {
        struct s2_cap_state prior = f.state;
        unsigned char guard = 0x93;
        forged = lease;
        if (i == 0) forged.generation++;
        if (i == 1) forged.logical++;
        if (i == 2) forged.physical++;
        if (i == 3) forged.bytes++;
        CHECK(s2_cap_read(&f.state, &forged, 0, &guard, 1) == -ESTALE && guard == 0x93);
        CHECK(s2_cap_write(&f.state, &forged, 0, &guard, 1) == -ESTALE);
        CHECK(s2_cap_publish(&f.state, &forged) == -ESTALE);
        CHECK(s2_cap_release(&f.state, &f.ops, &forged) == -ESTALE);
        CHECK(!memcmp(&prior, &f.state, sizeof(prior)));
    }
    memset(readback, 0x71, sizeof(readback));
    CHECK(s2_cap_read(&f.state, &lease, 0, NULL, 1) == -EINVAL);
    CHECK(s2_cap_write(&f.state, &lease, 0, NULL, 1) == -EINVAL);
    CHECK(s2_cap_read(&f.state, &lease, 0, readback, 0) == -EINVAL);
    CHECK(s2_cap_write(&f.state, &lease, 0, payload, 0) == -EINVAL);
    CHECK(s2_cap_read(&f.state, &lease, UINT64_MAX, readback, 1) == -ERANGE);
    CHECK(s2_cap_write(&f.state, &lease, UINT64_MAX, payload, 1) == -ERANGE);
    CHECK(s2_cap_read(&f.state, &lease, S2_CAP_TABLE_BYTES, readback, 1) == -ERANGE);
    CHECK(s2_cap_write(&f.state, &lease, S2_CAP_TABLE_BYTES - 1, payload, 2) == -ERANGE);
    CHECK(s2_cap_read(&f.state, &lease, 0, readback, SIZE_MAX) == -ERANGE);
    CHECK(s2_cap_write(&f.state, &lease, 0, payload, SIZE_MAX) == -ERANGE);
    CHECK(readback[0] == 0x71 && readback[sizeof(readback) - 1] == 0x71);
    CHECK(s2_cap_read(&f.state, NULL, 0, readback, 1) == -EINVAL);
    CHECK(s2_cap_stop(&f.state) == -EBUSY);
    old = lease;
    CHECK(!s2_cap_release(&f.state, &f.ops, &lease));
    CHECK(!f.backing.live_view && !f.backing.refs && f.backing.unmaps == 1);
    CHECK(s2_cap_read(&f.state, &old, 0, readback, 1) == -ESTALE);
    CHECK(!s2_cap_claim(&f.state, &f.ops, offset, &lease));
    CHECK(lease.generation == old.generation + 1);
    CHECK(s2_cap_read(&f.state, &old, 0, readback, 1) == -ESTALE);
    CHECK(s2_cap_write(&f.state, &old, 0, payload, 1) == -ESTALE);
    CHECK(s2_cap_publish(&f.state, &old) == -ESTALE);
    CHECK(s2_cap_release(&f.state, &f.ops, &old) == -ESTALE);
    CHECK(!s2_cap_release(&f.state, &f.ops, &lease));
    fixture_stop(&f);
}
struct thread_call { struct fixture *fixture; struct s2_cap_lease lease; int result; unsigned slot; };
static void *claim_thread(void *context)
{
    struct thread_call *call = context;
    assert(!pthread_mutex_lock(&call->fixture->lock));
    call->result = s2_cap_claim(&call->fixture->state, &call->fixture->ops, 0x27000, &call->lease);
    assert(!pthread_mutex_unlock(&call->fixture->lock));
    return NULL;
}
static void *rw_thread(void *context)
{
    struct thread_call *call = context;
    unsigned i;
    for (i = 0; i < 100; i++) {
        unsigned char data[32], readback[32];
        memset(data, (unsigned char)(call->slot * 131 + i), sizeof(data));
        assert(!pthread_mutex_lock(&call->fixture->lock));
        assert(!s2_cap_write(&call->fixture->state, &call->lease, call->slot * 64, data, sizeof(data)));
        assert(!s2_cap_read(&call->fixture->state, &call->lease, call->slot * 64, readback, sizeof(readback)));
        assert(!memcmp(data, readback, sizeof(data)));
        assert(!pthread_mutex_unlock(&call->fixture->lock));
    }
    return NULL;
}
static void concurrent_claim_and_access(void)
{
    struct fixture f;
    struct thread_call calls[2];
    pthread_t threads[2];
    unsigned i, winner;
    fixture_start(&f);
    for (i = 0; i < 2; i++) {
        calls[i] = (struct thread_call){.fixture = &f, .slot = i};
        CHECK(!pthread_create(&threads[i], NULL, claim_thread, &calls[i]));
    }
    for (i = 0; i < 2; i++) CHECK(!pthread_join(threads[i], NULL));
    CHECK((calls[0].result == 0 && calls[1].result == -EBUSY) ||
          (calls[1].result == 0 && calls[0].result == -EBUSY));
    CHECK(f.backing.maps == 1 && f.backing.refs == 1);
    winner = calls[0].result == 0 ? 0 : 1;
    calls[0].lease = calls[1].lease = calls[winner].lease;
    for (i = 0; i < 2; i++) CHECK(!pthread_create(&threads[i], NULL, rw_thread, &calls[i]));
    for (i = 0; i < 2; i++) CHECK(!pthread_join(threads[i], NULL));
    for (i = 0; i < 2; i++) CHECK(f.observer[0x27000 + i * 64] == (unsigned char)(i * 131 + 99));
    CHECK(!s2_cap_release(&f.state, &f.ops, &calls[0].lease));
    fixture_stop(&f);
}
/* Deliberately retained until process exit, modeling whole-instance destruction, never API drain. */
static struct fixture published;
static void publication(void)
{
    struct s2_cap_lease lease;
    const unsigned char input[20] = {0x51,0x72,0x93,0xb4,0xd5};
    unsigned char output[20];
    unsigned gets, maps;
    fixture_start(&published);
    CHECK(!s2_cap_claim(&published.state, &published.ops, 0x27000, &lease));
    CHECK(!s2_cap_write(&published.state, &lease, 0, input, sizeof(input)));
    gets = published.backing.gets; maps = published.backing.maps;
    CHECK(!s2_cap_publish(&published.state, &lease));
    CHECK(published.backing.refs == 1 && published.backing.gets == gets && published.backing.maps == maps);
    CHECK(s2_cap_publish(&published.state, &lease) == -EALREADY);
    CHECK(s2_cap_release(&published.state, &published.ops, &lease) == -EBUSY);
    CHECK(s2_cap_stop(&published.state) == -EBUSY);
    CHECK(published.backing.refs == 1 && !published.backing.puts && !published.backing.unmaps);
    reject_claim(&published, 0, -EBUSY);
    CHECK(!s2_cap_read(&published.state, &lease, 0, output, sizeof(output)));
    CHECK(!memcmp(input, output, sizeof(input)));
    CHECK(!memcmp(input, published.observer + 0x27000, sizeof(input)));
    roundtrip_bytes += sizeof(output);
    published.observer[0x27000] = 0x8a;
    CHECK(!s2_cap_read(&published.state, &lease, 0, output, 1) && output[0] == 0x8a);
    roundtrip_bytes++;
    CHECK(!s2_cap_write(&published.state, &lease, 19, input, 1));
    CHECK(published.observer[0x27000 + 19] == input[0]);
    roundtrip_bytes++;
}
int main(void)
{
    faults_and_bounds(); real_data_and_generations(); concurrent_claim_and_access(); publication();
    CHECK(real_maps == real_unmaps + 1 && published.backing.refs == 1);
    printf("STREAM2_LEASE_HOST_PASS {\"checks\":%u,\"real_slice_maps\":%u,\"real_slice_unmaps\":%u,"
           "\"roundtrip_bytes\":%u,\"fault_rollbacks\":%u,\"concurrent_transactions\":200,"
           "\"published_pins_remaining\":1,\"published_view_retained_until_process_exit\":true,"
           "\"kernel_vmap_executed\":false}\n", checks,real_maps,real_unmaps,roundtrip_bytes,fault_rollbacks);
    return 0;
}
