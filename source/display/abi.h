#ifndef A7M5_DISPLAY_ABI_H
#define A7M5_DISPLAY_ABI_H
#include "../ui/firmware-abi.h"
struct display_patch { uint32_t *at, original, installed; };
/* Relative padding bounds are generated from fixed original PT_LOADs. No VMA discovery authority. */
struct display_borrow {
    const struct ui_image *owner; /* verified libObj, held through successful restore */
    const struct ui_image *dataflow; /* optional verified second callsite owner; never borrowed */
    uintptr_t begin, end;
};
struct display_borrowed {
    void *page;
    uint64_t offset, device, inode;
    int active, fd, saved, restored;
    unsigned char before[4096], expected[4096];
};
struct display_code {
    struct display_patch patches[6]; size_t count;
    void *trampolines[2]; size_t trampoline_count;
    struct display_borrowed borrowed;
    uintptr_t pages[6]; size_t page_count;
    int live;
};
int display_image_open(void *,const struct ui_spec *,struct ui_image *);
void display_image_close(struct ui_image *);
int display_verify_file(const char *,unsigned kind); /* host guard entry */
int display_bl(uintptr_t site,uintptr_t target,uint32_t *word);
int display_code_install(struct display_code *,const uintptr_t *,const uint32_t *,const uintptr_t *,size_t,
                         const struct display_borrow *); /* NULL preserves free-gap-only behavior */
int display_code_restore(struct display_code *);
#endif
