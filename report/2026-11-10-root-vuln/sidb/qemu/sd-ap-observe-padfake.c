#include <stdint.h>
#include <stddef.h>
#include <sys/mman.h>
static unsigned char *pad;
int PFDRV_get_padding_buffer(void *vol, void *a, void *b) {
    (void)vol;
    if (!pad) pad = mmap(NULL, 0x20000, PROT_READ|PROT_WRITE, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
    if (pad == MAP_FAILED) return 1;
    if (a) *(void **)a = pad;
    if (b) *(void **)b = pad + 0x10000;
    return 0;
}
