"""Strict command/lease parser for the single-owner virtual key daemon."""
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def test_virtual_key_parser(tmp_path):
    source = tmp_path / 'test.c'
    source.write_text(r'''
#include "key_protocol.h"
#include <assert.h>
#include <stdint.h>
#include <string.h>
static void good(char *text, enum vp_key_action action, uint32_t key) {
    struct vp_key_command c; assert(!vp_key_parse(text, &c));
    assert(c.action == action && c.key == key);
}
static void bad(const char *text) { char copy[80]; assert(strlen(text)<sizeof(copy)); strcpy(copy,text); struct vp_key_command c; assert(vp_key_parse(copy, &c)); }
int main(void) {
    char a[]="tap MENU\n"; good(a,VP_CMD_TAP,0x1ab);
    char b[]=" on  ENTER  \r\n"; good(b,VP_CMD_ON,0x1ac);
    char c[]="off UP"; good(c,VP_CMD_OFF,3);
    char d[]="off DOWN"; good(d,VP_CMD_OFF,0x30);
    char e[]="on LEFT"; good(e,VP_CMD_ON,0x15);
    char f[]="tap RIGHT"; good(f,VP_CMD_TAP,0x1af);
    char g[]="snapshot\n"; good(g,VP_CMD_SNAPSHOT,0);
    char h[]="quit"; good(h,VP_CMD_QUIT,0);
    char *invalid[]={"","tap","MENU","tap 1ab","tap MENU extra","snapshot extra",
                     "on menu","hold MENU","off UNKNOWN","quit now"};
    for (unsigned i=0;i<sizeof(invalid)/sizeof(invalid[0]);++i) bad(invalid[i]);
    uint64_t value;
    assert(!vp_key_parse_u64("0x1",&value) && value==1);
    assert(!vp_key_parse_u64("0xffffffffffffffff",&value) && value==UINT64_MAX);
    const char *bad_values[]={"0","0x","0x0","1","0xz","0x10000000000000000","0x1x"};
    for (unsigned i=0;i<sizeof(bad_values)/sizeof(bad_values[0]);++i)
        assert(vp_key_parse_u64(bad_values[i],&value));
    return 0;
}
''')
    for name, flags in [('O2',['-O2']), ('sanitize',['-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer'])]:
        binary = tmp_path / name
        subprocess.run(['cc','-std=c11',*flags,'-Wall','-Wextra','-Werror',
                        '-I'+str(ROOT/'source/services/virtual-input'),str(source),
                        str(ROOT/'source/services/virtual-input/key_protocol.c'),'-o',str(binary)],check=True)
        subprocess.run([str(binary)],check=True,timeout=5)
