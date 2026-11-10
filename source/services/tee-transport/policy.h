/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef A7M5_TEE_TRANSPORT_POLICY_H
#define A7M5_TEE_TRANSPORT_POLICY_H
#define VTEE_PROFILE "virtual-tee-unavailable-v1"
#define VTEE_ALLOCATION_MAX (1024UL*1024UL)
#define VTEE_TOTAL_MAX (32UL*1024UL*1024UL)
#define VTEE_ITEM_NOT_FOUND 0xffff0008u
static inline int vtee_size_valid(unsigned long bytes,unsigned long align,unsigned long page)
{
    return page && !(page&(page-1)) && bytes && bytes<=VTEE_ALLOCATION_MAX &&
        align && !(align&(align-1)) && align<=page;
}
#endif
