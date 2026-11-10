// SPDX-License-Identifier: GPL-2.0-only
#define _GNU_SOURCE
#include "core.h"
#include <assert.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

static const struct s2_config config = {
    {{0x2f2000000ULL, 0x1000}, {0x2f2010000ULL, 0x4000}, {0x250000000ULL, 0x20000000}},
    0x640000000ULL, 0x20000000
};
static const char tokens[] = "memrsv=0x1000@0x2f2000000:uc "
    "memrsv=0x4000@0x2f2010000:uc memrsv=0x20000000@0x250000000:uc";
static unsigned checks, mappings, readback_bytes;
#define CHECK(x) do { assert(x); checks++; } while (0)
static struct s2_actor actor(void)
{
    return (struct s2_actor){(s2_u32)getpid(), 111, 222, 3, 0x111000UL, 0x222000UL};
}
static void put64(unsigned char *out, s2_u64 value)
{
    unsigned i;
    for (i = 0; i < 8; i++) out[i] = (unsigned char)(value >> (i * 8));
}
static void pair(unsigned char *out, s2_u64 base, s2_u64 length)
{
    put64(out, base); put64(out + 8, length);
}
static void table32(unsigned char *out, s2_u64 base, s2_u64 length)
{
    memset(out, 0, 32); pair(out, base, length);
}
static struct s2_fd fresh(void)
{
    struct s2_fd state = {0};
    struct s2_actor live = actor();
    CHECK(!s2_open(&state, &live));
    return state;
}
static void config_and_tokens(void)
{
    struct s2_config bad;
    char text[4096];
    unsigned i;
    CHECK(!s2_config_valid(&config));
    CHECK(s2_config_valid(NULL) == -EINVAL);
    CHECK(s2_model_matches(S2_UI_MODEL, sizeof(S2_UI_MODEL)));
    CHECK(!s2_model_matches(S2_UI_MODEL, sizeof(S2_UI_MODEL) - 1));
    CHECK(!s2_model_matches(S2_UI_MODEL "x", sizeof(S2_UI_MODEL) + 1));
    CHECK(!s2_model_matches(NULL, sizeof(S2_UI_MODEL)));
    for (i = 0; i < 3; i++) {
        bad = config; bad.backing[i].base = 0; CHECK(s2_config_valid(&bad) == -ERANGE);
        bad = config; bad.backing[i].length = 0; CHECK(s2_config_valid(&bad) == -ERANGE);
        bad = config; bad.backing[i].base++; CHECK(s2_config_valid(&bad) == -ERANGE);
        bad = config; bad.backing[i].length++; CHECK(s2_config_valid(&bad) == -ERANGE);
        bad = config; bad.backing[i].length = UINT64_MAX; CHECK(s2_config_valid(&bad) == -ERANGE);
    }
    bad = config; bad.logical_alias = 0; CHECK(s2_config_valid(&bad) == -ERANGE);
    bad = config; bad.logical_size = 0; CHECK(s2_config_valid(&bad) == -ERANGE);
    bad = config; bad.backing[2].base = 0x640000000ULL; CHECK(s2_config_valid(&bad) == -ERANGE);
    bad = config; bad.backing[0].length = 0x11000; CHECK(s2_config_valid(&bad) == -ERANGE);
    bad = config; bad.backing[1].length = 0xe000000; CHECK(s2_config_valid(&bad) == -ERANGE);
    bad = config; bad.backing[0].length = 0x10000; bad.backing[1].length = 0x20000;
    CHECK(!s2_config_valid(&bad));
    {
        struct s2_fd state = fresh();
        struct s2_actor live = actor();
        struct s2_plan plan;
        unsigned char raw[32];
        const char larger[] = "memrsv=0x10000@0x2f2000000:uc "
            "memrsv=0x20000@0x2f2010000:uc memrsv=0x20000000@0x250000000:uc";
        CHECK(s2_reservations_valid(&bad, tokens, strlen(tokens)) == -EPERM);
        CHECK(!s2_reservations_valid(&bad, larger, strlen(larger)));
        table32(raw, 0x2f2000000ULL, 0x10000);
        CHECK(!s2_ioctl(&state, &bad, &live, S2_SET_PHYS_TBL, raw, 32));
        CHECK(!s2_map_begin(&state, &live, 0x10000, 0, 3, 1, &plan));
        CHECK(plan.total == 0x10000 && plan.backing[0].length == 0x10000);
        table32(raw, 0x2f2010000ULL, 0x21000);
        CHECK(s2_ioctl(&state, &bad, &live, S2_SET_PHYS_TBL, raw, 32) == -ERANGE);
        CHECK(!s2_close(&state));
    }
    CHECK(!s2_reservations_valid(&config, tokens, strlen(tokens)));
    snprintf(text, sizeof(text), "console=ttyS0 memrsv=0x00C00000@0x204000000\n%s\t", tokens);
    CHECK(!s2_reservations_valid(&config, text, strlen(text)));
    CHECK(s2_reservations_valid(&config, tokens, sizeof(tokens)) == -EINVAL);
    CHECK(s2_reservations_valid(&config, tokens, strlen(tokens) - 1) < 0);
    snprintf(text, sizeof(text), "x%s", tokens);
    CHECK(s2_reservations_valid(&config, text, strlen(text)) < 0);
    snprintf(text, sizeof(text), "%s memrsv=0x1000@0x2f2000000:uc", tokens);
    CHECK(s2_reservations_valid(&config, text, strlen(text)) == -EPERM);
    snprintf(text, sizeof(text), "%s memrsv=0x1000@0x250001000:ex", tokens);
    CHECK(s2_reservations_valid(&config, text, strlen(text)) == -EPERM);
    snprintf(text, sizeof(text), "%s memrsv=0x10000000000000000@0x1000", tokens);
    CHECK(s2_reservations_valid(&config, text, strlen(text)) == -EOVERFLOW);
    snprintf(text, sizeof(text), "%s memrsv=0x1000@0xfffffffffffff000", tokens);
    CHECK(s2_reservations_valid(&config, text, strlen(text)) == -EINVAL);
    snprintf(text, sizeof(text), "%s memrsv=0x1000@0x3000:device", tokens);
    CHECK(s2_reservations_valid(&config, text, strlen(text)) == -EINVAL);
    snprintf(text, sizeof(text), "%s memrsv=0x0@0x3000", tokens);
    CHECK(s2_reservations_valid(&config, text, strlen(text)) == -EINVAL);
    snprintf(text, sizeof(text), "%s memrsv=0x1@0x3000", tokens);
    CHECK(s2_reservations_valid(&config, text, strlen(text)) == -EINVAL);
    snprintf(text, sizeof(text), "%s memrsv=0x1000@0x3000:ucX", tokens);
    CHECK(s2_reservations_valid(&config, text, strlen(text)) == -EINVAL);
    snprintf(text, sizeof(text), "%s memrsv=0x1000@0x3000", tokens);
    for (i = 0; i < 29; i++) strcat(text, " memrsv=0x1000@0x4000");
    CHECK(s2_reservations_valid(&config, text, strlen(text)) == -E2BIG);
}
static void tables_and_phases(void)
{
    struct s2_actor live = actor(), wrong;
    struct s2_fd first = fresh(), second = fresh(), before;
    struct s2_plan plan;
    unsigned char raw[18 * 16];
    unsigned i;
    table32(raw, 0x2f2000000ULL, 0x1000);
    CHECK(!s2_ioctl(&first, &config, &live, S2_SET_PHYS_TBL, raw, 32));
    table32(raw, 0x2f2010000ULL, 0x4000);
    CHECK(!s2_ioctl(&second, &config, &live, S2_SET_PHYS_TBL, raw, 32));
    before = first;
    CHECK(s2_ioctl(&first, &config, &live, S2_SET_PHYS_TBL, raw, 32) == -EBUSY);
    CHECK(!memcmp(&first, &before, sizeof(first)));
    CHECK(s2_ioctl(&first, &config, &live, 0xc0207805U, raw, 32) == -ENOTTY);
    CHECK(!memcmp(&first, &before, sizeof(first)));
    CHECK(!s2_map_begin(&second, &live, 0x4000, 0, 3, 1, &plan));
    CHECK(plan.count == 1 && plan.total == 0x4000 && plan.backing[0].base == 0x2f2010000ULL);
    CHECK(first.pending.count == 1 && !second.pending.count);
    CHECK(!s2_map_begin(&first, &live, 0x1000, 0, 3, 1, &plan));
    CHECK(s2_map_begin(&first, &live, 0x1000, 0, 3, 1, &plan) == -ENODATA);
    CHECK(!s2_close(&first)); CHECK(!s2_close(&second));
    first = fresh(); before = first;
    CHECK(s2_ioctl(&first, &config, &live, 0xc0047807U, raw, 32) == -ENOTTY);
    CHECK(s2_ioctl(&first, &config, &live, 0xc0047806U, raw, 32) == -ENOTTY);
    CHECK(s2_ioctl(&first, &config, &live, 0, raw, 32) == -ENOTTY);
    CHECK(s2_ioctl(&first, &config, &live, S2_SET_PHYS_TBL, NULL, 32) == -EMSGSIZE);
    CHECK(s2_ioctl(&first, &config, &live, S2_SET_PHYS_TBL, raw, 4) == -EMSGSIZE);
    CHECK(s2_ioctl(&first, &config, &live, S2_SET_PHYS_TBL, raw, 31) == -EMSGSIZE);
    CHECK(s2_ioctl(&first, &config, &live, S2_SET_PHYS_TBL, raw, 33) == -EMSGSIZE);
    memset(raw, 0, sizeof(raw));
    CHECK(s2_ioctl(&first, &config, &live, S2_SET_PHYS_TBL, raw, 16) == -EINVAL);
    CHECK(s2_ioctl(&first, &config, &live, S2_SET_PHYS_TBL, raw, 32) == -EINVAL);
    table32(raw, 0x2f2000000ULL, 0x1000);
    CHECK(s2_ioctl(&first, &config, &live, S2_SET_PHYS_TBL, raw, 16) == -EINVAL);
    for (i = 0; i < 9; i++) {
        static const struct s2_span bad[] = {
            {0, 0x1000}, {0x2f2000000ULL, 0}, {0x2f2000001ULL, 0x1000},
            {0x2f2000000ULL, 1}, {0x2f2000000ULL, 0x2000},
            {0x250000000ULL, 0x1000}, {0xfffffffffffff000ULL, 0x2000},
            {0x640000000ULL, UINT64_MAX}, {0x65ffff000ULL, 0x2000}
        };
        table32(raw, bad[i].base, bad[i].length);
        CHECK(s2_ioctl(&first, &config, &live, S2_SET_PHYS_TBL, raw, 32) < 0);
        CHECK(!memcmp(&first, &before, sizeof(first)));
    }
    for (i = 0; i < 17; i++) pair(raw + 16 * i, 0x2f2000000ULL, 0x1000);
    memset(raw + 17 * 16, 0, 16);
    CHECK(s2_ioctl(&first, &config, &live, S2_SET_PHYS_TBL, raw, sizeof(raw)) == -EMSGSIZE);
    CHECK(s2_ioctl(&first, &config, &live, S2_SET_PHYS_TBL, raw, 17 * 16) == -E2BIG);
    memset(raw + 16 * 16, 0, 16);
    CHECK(!s2_ioctl(&first, &config, &live, S2_SET_PHYS_TBL, raw, 17 * 16));
    CHECK(!s2_map_begin(&first, &live, 0x10000, 0, 3, 1, &plan));
    CHECK(plan.count == 16 && plan.total == 0x10000);
    table32(raw, 0x640001000ULL, 0x2000);
    CHECK(!s2_ioctl(&first, &config, &live, S2_SET_PHYS_TBL, raw, 32));
    CHECK(!s2_map_begin(&first, &live, 0x2000, 0, 3, 1, &plan));
    CHECK(plan.backing[0].base == 0x250001000ULL && plan.backing[0].length == 0x2000);
    for (i = 0; i < 7; i++) {
        wrong = live;
        switch (i) {
        case 0: wrong.tgid++; break;
        case 1: wrong.start_time_ns++; break;
        case 2: wrong.start_boottime_ns++; break;
        case 3: wrong.mm_cookie++; break;
        case 4: wrong.leader_cookie++; break;
        case 5: wrong.self_exec_id++; break;
        default: wrong.tgid = 0; break;
        }
        before = first;
        CHECK(s2_ioctl(&first, &config, &wrong, S2_SET_PHYS_TBL, raw, 32) == -EPERM);
        CHECK(s2_map_begin(&first, &wrong, 0x2000, 0, 3, 1, &plan) == -EPERM);
        CHECK(!memcmp(&before, &first, sizeof(first)));
    }
    CHECK(!s2_vma_get(&first)); CHECK(!s2_vma_get(&first));
    CHECK(s2_close(&first) == -EBUSY);
    CHECK(!s2_vma_put(&first)); CHECK(s2_close(&first) == -EBUSY);
    CHECK(!s2_vma_put(&first)); CHECK(!s2_close(&first));
    CHECK(s2_vma_put(&first) == -EINVAL);
    CHECK(s2_ioctl(&first, &config, &live, S2_SET_PHYS_TBL, raw, 32) == -EBADF);
}
static void mmap_rejections(void)
{
    static const struct { s2_u64 length, offset; unsigned prot, flags; } bad[] = {
        {0,0,3,1}, {1,0,3,1}, {0x2000,0,3,1}, {0x1000,1,3,1},
        {0x1000,UINT64_MAX,3,1}, {0x1000,0,0,1}, {0x1000,0,1,1},
        {0x1000,0,2,1}, {0x1000,0,7,1}, {0x1000,0,3,0},
        {0x1000,0,3,2}, {0x1000,0,3,3}, {0x1000,0,3,0x11}
    };
    struct s2_actor live = actor();
    size_t i;
    for (i = 0; i < sizeof(bad) / sizeof(*bad); i++) {
        struct s2_fd state = fresh();
        struct s2_plan out, before;
        unsigned char raw[32];
        table32(raw, 0x2f2000000ULL, 0x1000);
        CHECK(!s2_ioctl(&state, &config, &live, S2_SET_PHYS_TBL, raw, 32));
        memset(&out, 0xa5, sizeof(out)); before = out;
        CHECK(s2_map_begin(&state, &live, bad[i].length, bad[i].offset,
                           bad[i].prot, bad[i].flags, &out) == -EINVAL);
        CHECK(!state.pending.count && !memcmp(&out, &before, sizeof(out)));
        CHECK(s2_map_begin(&state, &live, 0x1000, 0, 3, 1, &out) == -ENODATA);
        CHECK(!s2_close(&state));
    }
}
static off_t physical_offset(s2_u64 address)
{
    static const off_t starts[3] = {0, 0x1000, 0x5000};
    unsigned i;
    for (i = 0; i < 3; i++)
        if (address >= config.backing[i].base &&
            address - config.backing[i].base < config.backing[i].length)
            return starts[i] + (off_t)(address - config.backing[i].base);
    abort();
}
static unsigned char *map_plan(int fd, const struct s2_plan *plan)
{
    unsigned char *out = mmap(NULL, plan->total, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    size_t at = 0;
    unsigned i;
    CHECK(out != MAP_FAILED);
    for (i = 0; i < plan->count; i++) {
        CHECK(mmap(out + at, plan->backing[i].length, PROT_READ | PROT_WRITE,
                   MAP_FIXED | MAP_SHARED, fd, physical_offset(plan->backing[i].base)) == out + at);
        at += plan->backing[i].length;
    }
    CHECK(at == plan->total);
    CHECK(!madvise(out, plan->total, MADV_DONTFORK));
    mappings++;
    return out;
}
static void exercise_backing(int fd, const unsigned char *raw, size_t bytes, s2_u64 length)
{
    struct s2_fd first = fresh(), second = fresh();
    struct s2_actor live = actor();
    struct s2_plan a, b;
    unsigned char *one, *two;
    size_t positions[3] = {0, (size_t)(length / 2), (size_t)(length - 64)};
    unsigned i, j;
    int mapping_fd = dup(fd);
    CHECK(mapping_fd >= 0);
    CHECK(!s2_ioctl(&first, &config, &live, S2_SET_PHYS_TBL, raw, bytes));
    CHECK(!s2_ioctl(&second, &config, &live, S2_SET_PHYS_TBL, raw, bytes));
    CHECK(!s2_map_begin(&first, &live, length, 0, 3, 1, &a));
    CHECK(!s2_map_begin(&second, &live, length, 0, 3, 1, &b));
    one = map_plan(mapping_fd, &a); two = map_plan(mapping_fd, &b);
    CHECK(!close(mapping_fd));
    CHECK(!s2_vma_get(&first)); CHECK(!s2_vma_get(&second));
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 64; j++) one[positions[i] + j] = (unsigned char)(i * 73 + j);
        CHECK(!memcmp(one + positions[i], two + positions[i], 64));
        two[positions[i] + 1] ^= 0x5a;
        CHECK(one[positions[i] + 1] == two[positions[i] + 1]);
        readback_bytes += 65;
    }
    CHECK(s2_close(&first) == -EBUSY);
    CHECK(!munmap(one, length)); CHECK(!s2_vma_put(&first)); CHECK(!s2_close(&first));
    CHECK(!munmap(two, length)); CHECK(!s2_vma_put(&second)); CHECK(!s2_close(&second));
}
static void real_backing(void)
{
    unsigned char raw[64], content[32];
    int fd = memfd_create("stream2-host-backing", MFD_CLOEXEC);
    unsigned i;
    CHECK(fd >= 0); CHECK(!ftruncate(fd, 0x20005000));
    for (i = 0; i < 3; i++) {
        table32(raw, i == 2 ? 0x640000000ULL : config.backing[i].base, config.backing[i].length);
        exercise_backing(fd, raw, 32, config.backing[i].length);
    }
    memset(raw, 0, sizeof(raw));
    pair(raw, 0x2f2013000ULL, 0x1000);
    pair(raw + 16, 0x640002000ULL, 0x2000);
    pair(raw + 32, 0x2f2000000ULL, 0x1000);
    exercise_backing(fd, raw, 64, 0x4000);
    CHECK(pread(fd, content, sizeof(content), physical_offset(0x250002000ULL)) == sizeof(content));
    /* Concatenated byte 0x2000 is alias physical +0x3000, with the middle sample pattern. */
    CHECK(pread(fd, content, sizeof(content), physical_offset(0x250003000ULL)) == sizeof(content));
    CHECK(content[0] == 73 && content[1] == (unsigned char)(74 ^ 0x5a));
    CHECK(!close(fd));
}
struct thread_input { struct s2_fd *state; pthread_mutex_t *lock; struct s2_actor actor; };
static void *thread_run(void *context)
{
    struct thread_input *input = context;
    unsigned char raw[32];
    struct s2_plan plan;
    unsigned i;
    table32(raw, 0x2f2000000ULL, 0x1000);
    for (i = 0; i < 200; i++) {
        assert(!pthread_mutex_lock(input->lock));
        assert(!s2_ioctl(input->state, &config, &input->actor, S2_SET_PHYS_TBL, raw, 32));
        assert(!s2_map_begin(input->state, &input->actor, 0x1000, 0, 3, 1, &plan));
        assert(!s2_vma_get(input->state)); assert(!s2_vma_put(input->state));
        assert(!pthread_mutex_unlock(input->lock));
    }
    return NULL;
}
static void threads_and_fork(void)
{
    struct s2_fd state = fresh();
    pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    struct thread_input input = {&state, &lock, actor()};
    pthread_t threads[2];
    pid_t child;
    int status;
    CHECK(!pthread_create(&threads[0], NULL, thread_run, &input));
    CHECK(!pthread_create(&threads[1], NULL, thread_run, &input));
    CHECK(!pthread_join(threads[0], NULL)); CHECK(!pthread_join(threads[1], NULL));
    CHECK(!state.pending.count && !state.vmas);
    child = fork(); CHECK(child >= 0);
    if (!child) {
        struct s2_actor inherited = actor();
        unsigned char raw[32];
        table32(raw, 0x2f2000000ULL, 0x1000);
        assert(s2_ioctl(&state, &config, &inherited, S2_SET_PHYS_TBL, raw, 32) == -EPERM);
        _exit(0);
    }
    CHECK(waitpid(child, &status, 0) == child);
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    CHECK(!s2_close(&state)); CHECK(!pthread_mutex_destroy(&lock));
}
int main(void)
{
    config_and_tokens(); tables_and_phases(); mmap_rejections(); real_backing(); threads_and_fork();
    printf("STREAM2_HOST_PASS {\"checks\":%u,\"real_mappings\":%u,\"readback_bytes\":%u,"
           "\"thread_transactions\":400,\"actual_fork_actor_rejection\":true,"
           "\"exec_identity_change_modeled\":true,\"kernel_vma_executed\":false}\n",
           checks, mappings, readback_bytes);
    return 0;
}
