/* SPDX-License-Identifier: GPL-2.0-only */
#include "key_protocol.h"
#include <ctype.h>
#include <string.h>

static const struct { const char *name; vp_u32 key; } keys[] = {
    {"MENU",0x1ab},{"ENTER",0x1ac},{"UP",3},{"DOWN",0x30},{"LEFT",0x15},{"RIGHT",0x1af}
};

static char *token(char **cursor)
{
    char *p=*cursor;
    while (*p==' ' || *p=='\t') ++p;
    if (!*p || *p=='\n' || *p=='\r') { *cursor=p; return NULL; }
    char *result=p;
    while (*p && *p!=' ' && *p!='\t' && *p!='\n' && *p!='\r') ++p;
    if (*p) *p++=0;
    *cursor=p;
    return result;
}

int vp_key_parse(char *line, struct vp_key_command *command)
{
    if (!line || !command) return -1;
    memset(command,0,sizeof(*command));
    char *cursor=line,*action=token(&cursor),*name=token(&cursor);
    if (!action) return -1;
    if (!strcmp(action,"snapshot") || !strcmp(action,"quit")) {
        if (name || token(&cursor)) return -1;
        command->action=!strcmp(action,"snapshot") ? VP_CMD_SNAPSHOT : VP_CMD_QUIT;
        return 0;
    }
    if (strcmp(action,"tap") && strcmp(action,"on") && strcmp(action,"off")) return -1;
    if (!name || token(&cursor)) return -1;
    for (unsigned i=0;i<sizeof(keys)/sizeof(keys[0]);++i) if (!strcmp(name,keys[i].name)) {
        command->action=!strcmp(action,"tap") ? VP_CMD_TAP : !strcmp(action,"on") ? VP_CMD_ON : VP_CMD_OFF;
        command->key=keys[i].key;
        return 0;
    }
    return -1;
}

int vp_key_parse_u64(const char *text, vp_u64 *value)
{
    if (!text || !value || text[0]!='0' || text[1]!='x' || !isxdigit((unsigned char)text[2])) return -1;
    vp_u64 result=0;
    for (const unsigned char *p=(const unsigned char *)text+2;*p;++p) {
        if (!isxdigit(*p) || result>(UINT64_MAX>>4)) return -1;
        unsigned digit=(unsigned)(isdigit(*p) ? *p-'0' : tolower(*p)-'a'+10);
        if (result>(UINT64_MAX-digit)/16) return -1;
        result=result*16+digit;
    }
    if (!result) return -1;
    *value=result;
    return 0;
}
