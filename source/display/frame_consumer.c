#include "frame_consumer.h"
#include <string.h>

int fc_copy_proxy(const struct fc_native *a, void *proxy,
                  const struct fc_update *prepared, void *destination,
                  size_t capacity, struct fc_pixels *metadata)
{
    if (!a || !proxy || !prepared || !destination || !metadata ||
        !a->libobj_base || !a->select_bitmap || !a->addref || !a->release ||
        !a->read_lock || !a->read_unlock || !a->allocated_rect || !a->physical ||
        !a->row_pixels || !a->size || !a->format || !a->readable || !a->try_raster || !a->unlock_raster)
        return -1;
    struct fc_update record;
    memcpy(&record, prepared, sizeof record);
    if (record.output_target != 32 || !record.width || !record.height || !record.physical ||
        !record.target.width || !record.target.height)
        return -1;
    void *bitmap = a->select_bitmap(proxy);
    if (!bitmap) return -1;
    uintptr_t vptr;
    memcpy(&vptr, bitmap, sizeof vptr);
    if (a->libobj_base > UINTPTR_MAX - FC_BITMAP_VPTR ||
        vptr != a->libobj_base + FC_BITMAP_VPTR || a->addref(bitmap))
        return -1;

    const void *bits = NULL;
    int reader = a->read_lock(bitmap, 0, &bits) == 0;
    int raster = 0, ok = reader && bits;
    struct fc_pixels result = {.bitmap = (uintptr_t)bitmap};
    const struct fc_rect *allocated = NULL;
    int16_t rows = 0;
    if (ok) { raster = a->try_raster() == 0; ok = raster; }
    if (ok) ok = !a->allocated_rect(bitmap, &allocated) && allocated &&
        !a->physical(bitmap, &result.physical) && !a->row_pixels(bitmap, &rows) &&
        !a->size(bitmap, &result.bytes) && !a->format(bitmap, &result.format);
    if (ok) {
        result.width = allocated->width;
        result.height = allocated->height;
        result.row_pixels = rows > 0 ? (uint32_t)rows : 0;
        ok = result.width == record.width && result.height == record.height &&
             result.row_pixels >= result.width && result.format == 1 &&
             result.physical == record.physical &&
             result.bytes == (uint64_t)result.row_pixels * result.height * 2 &&
             result.bytes <= capacity && a->select_bitmap(proxy) == bitmap &&
             a->readable(bits, (size_t)result.bytes);
    }
    if (ok) {
        uintptr_t src = (uintptr_t)bits, dst = (uintptr_t)destination;
        ok = result.bytes <= UINTPTR_MAX - src && result.bytes <= UINTPTR_MAX - dst &&
             (src + result.bytes <= dst || dst + result.bytes <= src);
        if (ok) memcpy(destination, bits, (size_t)result.bytes);
    }
    if (raster && a->unlock_raster()) ok = 0;
    if (reader && a->read_unlock(bitmap)) ok = 0;
    if (a->release(bitmap)) ok = 0;
    if (!ok) return -1;
    *metadata = result;
    return 0;
}
