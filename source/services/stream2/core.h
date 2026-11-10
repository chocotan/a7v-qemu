/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef M5_STREAM2_CORE_H
#define M5_STREAM2_CORE_H
#ifdef __KERNEL__
#include <linux/types.h>
#include <linux/string.h>
#include <linux/errno.h>
typedef u64 s2_u64;
typedef u32 s2_u32;
#else
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <errno.h>
typedef uint64_t s2_u64;
typedef uint32_t s2_u32;
#endif
#define S2_SET_PHYS_TBL 0xc0047805U
#define S2_MAX_SEGMENTS 16U
#define S2_PAIR_BYTES 16U
#define S2_PAGE 0x1000ULL
#define S2_UI_MODEL "A7M5 isolated QEMU bring-up"
#define S2_PROT_RW 3U
#define S2_MAP_SHARED 1U
struct s2_span { s2_u64 base, length; };
struct s2_config {
    struct s2_span backing[3];
    s2_u64 logical_alias, logical_size;
};
struct s2_actor {
    s2_u32 tgid;
    s2_u64 start_time_ns, start_boottime_ns, self_exec_id;
    unsigned long leader_cookie, mm_cookie;
};
struct s2_plan {
    struct s2_span backing[S2_MAX_SEGMENTS];
    s2_u64 total;
    unsigned count;
};
struct s2_fd {
    struct s2_actor owner;
    struct s2_plan pending;
    unsigned long vmas;
    int active;
};
int s2_model_matches(const void *data, int bytes);
int s2_config_valid(const struct s2_config *config);
/* Exact canonical tokens, including :uc, each present once as a whole token. */
int s2_reservations_valid(const struct s2_config *config, const char *text, size_t bytes);
int s2_actor_matches(const struct s2_actor *saved, const struct s2_actor *live);
int s2_open(struct s2_fd *state, const struct s2_actor *actor);
/* Caller serializes each file; only the direct native 64-bit user table is supported. */
int s2_ioctl(struct s2_fd *state, const struct s2_config *config, const struct s2_actor *actor,
             unsigned command, const void *table, size_t bytes);
/* An owner mmap attempt consumes its table even when length/prot/offset is rejected. */
int s2_map_begin(struct s2_fd *state, const struct s2_actor *actor, s2_u64 length,
                 s2_u64 offset, unsigned prot, unsigned flags, struct s2_plan *plan);
int s2_vma_get(struct s2_fd *state);
int s2_vma_put(struct s2_fd *state);
/* Called at final fput, after all VMA vm_file references are gone. */
int s2_close(struct s2_fd *state);
#endif
