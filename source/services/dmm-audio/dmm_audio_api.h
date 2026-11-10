/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_DMM_AUDIO_API_H
#define A7M5_DMM_AUDIO_API_H
#ifdef __KERNEL__
#include <linux/types.h>
#include <linux/string.h>
typedef u64 da_u64;
typedef u32 da_u32;
#else
#include <stdint.h>
#include <stddef.h>
#include <string.h>
typedef uint64_t da_u64;
typedef uint32_t da_u32;
#endif
#define DA_MODEL "functional-audio-unit063a-v1"
#define DA_DT_MODEL "A7M5 isolated QEMU bring-up"
#define DA_UNIT 0x63au
#define DA_EXTENT 0x700u
#define DA_POOL 0x21u
#define DA_QID 0x9061003cu
#define DA_BYTES 0x200300u
#define DA_EXTRA 0x100u
#define DA_VIEW 0x201000u
#define DA_SLOTS 2u
#define DA_ROOT 0x222000000ULL
#define DA_ROOT_BYTES 0x10d00000ULL
#define DA_DDR_BEGIN 0x200000000ULL
#define DA_DDR_END 0x300000000ULL
#define DA_PAGE_BYTES 0x1000u
#define DA_RESERVED (DA_SLOTS * DA_VIEW)
#define DA_BAD (-1024)
#define DA_BUSY (-1018)
#define DA_STOPPED (-1020)
#define DA_NOT_CALLED 1
#define DA_ABI 3u
#define DA_ID_ASSETS 2u
#define DA_ID_RESIDENT 4u
#define DA_ID_OWNED_PAGES 8u
#define DA_ID_READY (DA_ID_OWNED_PAGES|DA_ID_ASSETS|DA_ID_RESIDENT)
struct da_actor {
    da_u32 tgid, is_im;
    da_u64 start_time, start_boottime, self_exec_id, leader_cookie, mm_cookie;
};
struct da_lease { da_u64 instance, serial, physical, bytes; da_u32 handle, slot; };
struct da_queue { da_u32 queued, async_callbacks, broadcast, sync_callback; };
enum da_owner { DA_NONE, DA_CALLER, DA_PROVIDER, DA_QUEUE, DA_FREED };
struct da_record {
    da_u64 sequence, request_pointer, reply_pointer;
    struct da_actor actor;
    struct da_lease lease;
    da_u32 qid, source;
    int size, synchronous, error, map_rc, unmap_rc, queue_rc, allocate_rc, send_rc, request_free_rc, reply_free_rc;
    unsigned raw_bytes, published;
    enum da_owner request_owner, reply_owner;
    unsigned char raw[40], reply[40];
};
struct da_identity {
    da_u32 abi, size;
    da_u64 instance, physical, span_bytes;
    da_u32 wire_bytes, owned_bytes, slots, flags;
    char model[32];
};
/* Borrowed for this synchronous call only; never retained by the allocator. */
struct da_guard { int (*interrupted)(void *); void *context; };
#ifdef __KERNEL__
int a7m5_dmm_audio_identity(struct da_identity *);
int a7m5_dmm_audio_transport(const struct da_actor *,int,da_u32,da_u32,void *,int,
                            struct da_record *,const struct da_guard *);
#endif
#endif
