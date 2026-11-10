/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef M5_SETUP_MONITOR_H
#define M5_SETUP_MONITOR_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "abi.h"
static inline int m5_setup_selected(void)
{
    const char *p=getenv("A7M5_UI_SETUP_PROFILE");
    return p && !strcmp(p,A7M5_UI_SETUP_PROFILE);
}
static inline int m5_setup_media_selected(void)
{
    const char *media=getenv("A7M5_UI_SETUP_MEDIA");
    return media && (!strcmp(media,A7M5_UI_SETUP_MEDIA_SIMULATED) || !strcmp(media,A7M5_UI_SETUP_MEDIA_EMPTY));
}
/* Records the AP reads during bring-up that we do not model yet. They are answered with an
 * explicit virtual zero byte so a missing model does not look like a transport error. */
static inline int m5_setup_default_id(uint32_t id)
{
    static const uint32_t ids[]={0x0005066aU,0x0005007bU,0x003e0005U,0x00e70003U,
                                 0x80924127U,0x832f0a18U,
                                 /* libNetServiceEther e644/e654: 1B saved-config flag;
                                  * zero selects its original unconfigured-info branch. */
                                 0x02d50014U};
    const char *p=getenv("A7M5_UI_SETUP_DEFAULTS");
    unsigned i;
    if (!p || strcmp(p,"virtual-zero-v1")) return 0;
    for (i=0;i<sizeof(ids)/sizeof(ids[0]);i++) if (id==ids[i]) return 1;
    return 0;
}
static inline int m5_setup_id(uint32_t id)
{
    const char *locale=getenv("A7M5_UI_SETUP_LOCALE");
    return id==A7M5_UI_SETUP_REQUEST || id==A7M5_UI_SETUP_MIRROR || id==A7M5_UI_SETUP_GUIDE ||
           m5_setup_default_id(id) ||
           (locale && !strcmp(locale,A7M5_UI_SETUP_LOCALE_ENGLISH) && m5_setup_locale_index(id)>=0) ||
           (m5_setup_media_selected() && m5_setup_media_index(id)>=0);
}
/* Weak references keep existing standalone monitor consumers build-compatible. Selected
 * profiles fail closed if the client is missing; production build always links it. */
extern int a7m5_setup_monitor_backup(unsigned,uint32_t,uint32_t,void *,int) __attribute__((weak));
/* Original Backup_read_multi has two arguments and a zero-terminated ID array. */
extern int a7m5_setup_monitor_media_multi(uint32_t *,void **) __attribute__((weak));
extern int a7m5_setup_monitor_direct(void *,int (*)(uint32_t,void *)) __attribute__((weak));
#endif
