#ifndef A7M5_UI_FIRMWARE_ABI_H
#define A7M5_UI_FIRMWARE_ABI_H
#include <stddef.h>
#include <stdint.h>
struct ui_pin { uintptr_t va; size_t bytes; const char *data; };
struct ui_slot { uintptr_t va, original; };
struct ui_spec {
    const char *name,*sha;
    size_t bytes;
    const char *anchor;
    uintptr_t anchor_va;
    size_t executable_bytes;
    const struct ui_pin *pins;
    size_t pin_count;
    const struct ui_slot *slots;
    size_t slot_count;
};
struct ui_image { uintptr_t base; void *file; size_t bytes; int fd; const struct ui_spec *spec; };
struct ui_patch { uintptr_t *slot, original, replacement; };
int a7m5_ui_verify_file(const char *, unsigned library); /* host-testable SHA and byte guards */
int ui_image_open(void *,unsigned library,struct ui_image *);
void ui_image_close(struct ui_image *);
int ui_memory(const void *,size_t,int protection);
int ui_patch_words(const struct ui_patch *,size_t,int undo); /* 6 = live hooks need recovery; retain DSO */
#endif
