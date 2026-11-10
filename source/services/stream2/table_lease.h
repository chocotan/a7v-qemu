/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef M5_STREAM2_TABLE_LEASE_H
#define M5_STREAM2_TABLE_LEASE_H
#ifdef __KERNEL__
#include <linux/types.h>
#else
#include <stdint.h>
#include <stddef.h>
typedef uint64_t u64;
#endif
#define S2_CAP_LEASE_VERSION 1U
#define S2_CAP_TABLE_BYTES 0x4014ULL

/* A copyable descriptor, never a kernel pointer. All fields must be preserved. */
struct s2_cap_lease { u64 generation, logical, physical, bytes; };

/* Sleepable normal-module API; offset is explicit and page-aligned within window only. */
int a7m5_stream2_cap_claim(u64 table_offset, struct s2_cap_lease *out);
int a7m5_stream2_cap_read(const struct s2_cap_lease *lease, u64 offset, void *out, size_t bytes);
int a7m5_stream2_cap_write(const struct s2_cap_lease *lease, u64 offset, const void *in, size_t bytes);
/* Mark external publication; the claim's self-pin then lasts until VM destruction. */
int a7m5_stream2_cap_publish(const struct s2_cap_lease *lease);
/* Only unpublished leases can be released. Published leases return -EBUSY. */
int a7m5_stream2_cap_release(const struct s2_cap_lease *lease);
#endif
