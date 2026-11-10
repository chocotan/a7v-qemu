#include "frame_consumer.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct bitmap_fixture { uintptr_t vptr; uint16_t pixels[12]; } first, second;
static void *selected;
static unsigned refs, readers, raster, select_calls;
static int fail_stage, switch_source;
static struct fc_rect rectangle = {0, 0, 3, 3};
static struct fc_update update = {32, 3, 3, {0, 0, 3, 3}, 0x123456780};
static void *select_bitmap(void *p) {
    assert(p == &selected); ++select_calls;
    return switch_source && select_calls > 1 ? &second : selected;
}
static int addref(void *b) { assert(b == &first); if (fail_stage == 1) return -1; ++refs; return 0; }
static int release(void *b) { assert(b == &first && refs == 1 && !readers && !raster); --refs; return fail_stage == 10 ? -1 : 0; }
static int read_lock(void *b, int32_t t, const void **bits) {
    assert(b == &first && refs == 1 && !readers && t == 0);
    if (fail_stage == 2) return -8;
    ++readers; *bits = fail_stage == 11 ? NULL : first.pixels; return 0;
}
static int read_unlock(void *b) { assert(b == &first && readers == 1 && !raster); --readers; return fail_stage == 9 ? -1 : 0; }
static int try_raster(void) { assert(readers == 1); if (fail_stage == 3) return -1; ++raster; return 0; }
static int unlock_raster(void) { assert(readers == 1 && raster == 1); --raster; return fail_stage == 8 ? -1 : 0; }
static int allocated_rect(void *b, const struct fc_rect **r) { assert(b == &first && readers && raster); *r = &rectangle; return fail_stage == 4 ? -1 : 0; }
static int physical(void *b, uint64_t *p) { assert(b == &first && readers && raster); *p = update.physical + (fail_stage == 5); return 0; }
static int row_pixels(void *b, int16_t *r) { assert(b == &first && readers && raster); *r = fail_stage == 6 ? -1 : 4; return 0; }
static int size(void *b, uint64_t *s) { assert(b == &first && readers && raster); *s = sizeof first.pixels; return 0; }
static int format(void *b, uint32_t *f) { assert(b == &first && readers && raster); *f = fail_stage == 7 ? 7 : 1; return 0; }
static int readable(const void *p, size_t n) { return p == first.pixels && n == sizeof first.pixels; }
int main(void) {
    struct fc_native api = {0x100000000, select_bitmap, addref, release, read_lock, read_unlock,
        allocated_rect, physical, row_pixels, size, format, readable, try_raster, unlock_raster};
    first.vptr = api.libobj_base + FC_BITMAP_VPTR; second.vptr = first.vptr;
    for (unsigned i = 0; i < 12; ++i) { first.pixels[i] = (uint16_t)(i * 0x1111); second.pixels[i] = 0xbeef; }
    selected = &first;
    unsigned char out[24];
    struct fc_pixels result, unchanged;
    memset(&unchanged, 0x3a, sizeof unchanged); result = unchanged;
    assert(!fc_copy_proxy(&api, &selected, &update, out, sizeof out, &result));
    assert(!memcmp(out, first.pixels, sizeof out));
    assert(result.bitmap == (uintptr_t)&first && result.physical == update.physical);
    assert(result.width == 3 && result.height == 3 && result.row_pixels == 4 && result.bytes == 24 && result.format == 1);
    for (fail_stage = 1; fail_stage <= 11; ++fail_stage) {
        result = unchanged; select_calls = 0;
        assert(fc_copy_proxy(&api, &selected, &update, out, sizeof out, &result));
        assert(!memcmp(&result, &unchanged, sizeof result));
        assert(!refs && !readers && !raster);
    }
    fail_stage = 0; switch_source = 1; select_calls = 0;
    assert(fc_copy_proxy(&api, &selected, &update, out, sizeof out, &result));
    assert(!refs && !readers && !raster);
    switch_source = 0; select_calls = 0;
    assert(fc_copy_proxy(&api, &selected, &update, out, 23, &result));
    assert(fc_copy_proxy(&api, &selected, &update, first.pixels, sizeof first.pixels, &result));
    first.vptr++;
    assert(fc_copy_proxy(&api, &selected, &update, out, sizeof out, &result));
    first.vptr--;
    struct fc_update wrong = update; wrong.width++;
    assert(fc_copy_proxy(&api, &selected, &wrong, out, sizeof out, &result));
    memset(&wrong, 0, sizeof wrong);
    assert(fc_copy_proxy(&api, &selected, &wrong, out, sizeof out, &result));
    assert(fc_copy_proxy(NULL, &selected, &update, out, sizeof out, &result));
    assert(!refs && !readers && !raster);
    puts("FRAME_CONSUMER_HOST_PASS: real copy, row padding, wrong source, 11 failure/cleanup edges, bounds/alias/vptr/empty guards");
    return 0;
}
