/* UI-only diagnostic fallback: a missing optional BT log object cannot serialize.
 * Original BTBlogRecord/ErrorRecord skip publication when serializeData returns false. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdint.h>
#include <stddef.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef unsigned (*serializer)(void *, unsigned char *, size_t, unsigned char, uint16_t, int);
unsigned m5_bt_serialize(void *, unsigned char *, size_t, unsigned char, uint16_t, int)
    __asm__("_ZN8BTUtils_6BTBlog13serializeDataEPhmhti");
unsigned m5_bt_serialize(void *self, unsigned char *buffer, size_t size,
                         unsigned char type, uint16_t code, int value)
{
    static _Atomic(serializer) native;
    const char *flag = getenv("A7M5_UI_BT_LOG_GUARD");
    if (!self && flag && !strcmp(flag, "1")) {
        static _Atomic unsigned reported;
        if (!atomic_exchange(&reported, 1)) {
            static const char message[] = "M5_BT_LOG_UNAVAILABLE null-object serialize=0; no log published\n";
            (void)write(2, message, sizeof(message) - 1);
        }
        return 0;
    }
    serializer original = atomic_load_explicit(&native, memory_order_acquire);
    if (!original) {
        void *symbol = dlsym(RTLD_NEXT, "_ZN8BTUtils_6BTBlog13serializeDataEPhmhti");
        memcpy(&original, &symbol, sizeof(original));
        if (!original) _exit(126);
        atomic_store_explicit(&native, original, memory_order_release);
    }
    return original(self, buffer, size, type, code, value);
}
