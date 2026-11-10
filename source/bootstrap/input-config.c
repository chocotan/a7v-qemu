/* SPDX-License-Identifier: GPL-2.0-only */
#include "input-config.h"
#include "../services/virtual-input/keys.h"
#include <virtual_input_config_generated.h>
#include <errno.h>
#include <string.h>
#if !defined(__BYTE_ORDER__) || __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "The original configuration wire format requires a little-endian target"
#endif
#ifndef A7M5_INPUT_STATUS_QID
#error "Build must generate one explicit status queue ID for config and module"
#endif
_Static_assert((A7M5_INPUT_STATUS_QID>>28)==8 && (A7M5_INPUT_STATUS_QID&0x7fff)!=0 &&
               (A7M5_INPUT_STATUS_QID&0x8000)==0 && (A7M5_INPUT_STATUS_QID&0xffff)!=0x20 &&
               A7M5_INPUT_STATUS_QID!=0xa5a5a5a5u,"owned local status queue required");
struct input_blob {
    uint32_t header[4];
    uint32_t rows[VP_KEY_COUNT+2][12];
    uint32_t terminator[4];
};
/* Ordinary tact policy: opaque diagnostics/dummies, priority/group/repeat/flags are zero. */
#define CONFIG_ROW(name,code) {0,0,code,0,0,0,0,0,0,A7M5_INPUT_STATUS_QID,0,0},
static const struct input_blob blob={
    {0,(VP_KEY_COUNT+2)*0x30,2,(VP_KEY_COUNT+2)*0x30},
    {VP_KEY_ROWS(CONFIG_ROW)
     /* Native UI's1085-key list also subscribes: libObj+d2164 requires sharing bit6. */
     {0,0,0x0c000003u,0,0,0,0,0,0x40,0,0,0},
     {0,0,0x0c000004u,0,0,0,0,0,0x40,0,0,0}}, 
    {0,0,0,0}
};
#undef CONFIG_ROW
_Static_assert(sizeof(blob)==A7M5_INPUT_CONFIG_BYTES,"record stream size");
_Static_assert(offsetof(struct input_blob,rows)==16,"record payload");
_Static_assert(offsetof(struct input_blob,terminator)==400,"type0 terminator");
int a7m5_input_config_size(const char *profile,uint32_t id)
{
    if (!profile || strcmp(profile,VP_PROFILE) || id!=A7M5_INPUT_CONFIG_ID) return -ENOENT;
    return (int)sizeof(blob);
}
int a7m5_input_config_copy(const char *profile,uint32_t id,void *output,size_t capacity)
{
    int bytes=a7m5_input_config_size(profile,id);
    if (bytes<0) return bytes;
    if (!output) return -EINVAL;
    if (capacity<(size_t)bytes) return -EMSGSIZE;
    memcpy(output,&blob,sizeof(blob));
    return bytes;
}
int a7m5_input_config_read(const char *profile,uint32_t id,void *output)
{
    return a7m5_input_config_copy(profile,id,output,sizeof(blob));
}
uint32_t a7m5_input_config_status_qid(void) { return A7M5_INPUT_STATUS_QID; }
