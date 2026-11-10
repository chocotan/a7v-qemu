/* SPDX-License-Identifier: GPL-2.0-only */
/* Size-scoped operator new accommodation for the isolated A7M5 bring-up.
 *
 * libObj.so CInfraIndctrConf::create() (0xca1fc) does:
 *     p = operator new(0x50);
 *     log(p, ..., *(void **)(p + 40) + 16);   <- 0xca1ec
 *     *singleton = p;
 * The singleton lives in .bss, so the very first call always takes this path, and
 * on the device it only survives because the firmware allocator hands back reused
 * memory whose +40 still holds a live pointer. A deterministic zeroed heap makes
 * +40 NULL and the log dereference faults.
 *
 * This shim therefore writes a valid, process-owned pointer at +40 for allocations
 * of exactly 0x50 bytes. It is an explicit virtualisation of an uninitialised read,
 * not a claim about the firmware's real allocator, and every other size is passed
 * through untouched. Enable with A7M5_UI_NEW_SHIM=1.
 */
#define _GNU_SOURCE
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CONF_BYTES 0x50
#define MEMBER_OFFSET 40
#define STUB_BYTES 0x40

static void *stub;

void *_Znwm(unsigned long bytes)
{
    void *block = malloc((size_t)bytes);
    const char *flag = getenv("A7M5_UI_NEW_SHIM");

    if (block && flag && flag[0] == '1' && flag[1] == '\0' && bytes == CONF_BYTES) {
        if (!stub) stub = calloc(1, STUB_BYTES);
        if (stub) {
            void *value = stub;
            memcpy((char *)block + MEMBER_OFFSET, &value, sizeof(value));
            {   /* one line of evidence, once per process */
                static int reported;
                if (!reported) {
                    reported = 1;
                    static const char note[] =
                        "M5_NEW_SHIM size=0x50 member+40=valid-stub (uninitialised-read accommodation)\n";
                    (void)!write(2, note, sizeof(note) - 1);
                }
            }
        }
    }
    return block;
}
