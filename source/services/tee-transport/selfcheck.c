/* SPDX-License-Identifier: GPL-2.0-only */
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include "policy.h"
int main(void)
{
    unsigned long page=4096;
    unsigned n;
    assert(VTEE_ITEM_NOT_FOUND==0xffff0008u);
    assert(!vtee_size_valid(0,page,page));
    assert(!vtee_size_valid(ULONG_MAX,page,page));
    assert(!vtee_size_valid(VTEE_ALLOCATION_MAX+1,page,page));
    assert(!vtee_size_valid(4096,8192,page));
    assert(!vtee_size_valid(4096,3,page));
    assert(!vtee_size_valid(4096,0,page));
    assert(!vtee_size_valid(4096,page,0));
    assert(!vtee_size_valid(4096,page,3000));
    for (n=1;n<=VTEE_ALLOCATION_MAX;n+=997)
        assert(vtee_size_valid(n,page,page));
    assert(vtee_size_valid(VTEE_ALLOCATION_MAX,8,page));
    assert(VTEE_TOTAL_MAX==32UL*VTEE_ALLOCATION_MAX);
    puts("VTEE_POLICY_HOST_PASS context_and_shared_RAM_require_native_check TA_success=0");
    return 0;
}
