import sys, struct
sys.path.insert(0, '.')
import harness as H
from unicorn import *
from unicorn import UcError
from unicorn.arm64_const import *

LIB = "/home/choco/Downloads/20261009sony7c2/final/a7m5-qemu/runtime/original-usr/lib/libmpr.so"
DB  = "/mnt/sd1/PRIVATE/DATABASE/DATABASE.BIN"
SEL = 0x1ef6f0
db = open(DB,'rb').read()
uc = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
H.load_elf(uc, LIB)
und, n = H.apply_elf_relocs(uc, LIB)
stubs = H.Stubs()
heap_ptr = H.setup_common(uc, stubs, db, card_image=False)
impl = {"strnlen": stubs.get("strnlen"), "strncpy": stubs.get("strncpy"),
    "memset": stubs.get("memset"), "memcmp": stubs.get("memcmp"),
    "__strncpy_chk": stubs.get("strncpy_chk"), "__stack_chk_fail": stubs.get("brk"),
    "malloc": stubs.get("malloc", heap=heap_ptr), "_Znwm": stubs.get("malloc", heap=heap_ptr),
    "_Znam": stubs.get("malloc", heap=heap_ptr), "realloc": stubs.get("ret0"), "free": stubs.get("ret0"),
    "pthread_mutex_lock": stubs.get("ret0"), "pthread_mutex_unlock": stubs.get("ret0"),
    "pthread_rwlock_unlock": stubs.get("ret0"),
    "pthread_rwlock_rdlock": stubs.get("ret0"),
    "_ZN3mpr6thread6rwLock6rdlockEv": stubs.get("ret0"), "_ZN3mpr6thread6rwLock6unlockEv": stubs.get("ret0"),
    "?": stubs.get("ret0")}
for slot,name in und.items():
    if name in impl: uc.mem_write(slot, impl[name].to_bytes(8,"little"))
# sidb 日志函数入口 -> ret（绕过 osal_valloc_msg_wait 跨进程依赖）
uc.mem_write(0x1e8a70, stubs.code("ret"))
stubs.flush(uc)
uc.mem_write(0x4e77a8 + 4, (3).to_bytes(4, "little"))
uc.mem_write(0x4e77bc + 1*0x80, b"A")

trace=[]
def hook(uc, addr, size, ud):
    trace.append(addr)
    if len(trace)>4000: trace.pop(0)
uc.hook_add(UC_HOOK_CODE, hook)
RET_PATHS={0x1ef990:0x409,0x1ef998:0x402,0x1ef9a0:0x406}
def hook2(uc, addr, size, ud):
    if addr in RET_PATHS: print('RET via',hex(addr),'=',RET_PATHS[addr])
    if addr in (0x1ef88c,0x1ef7f0,0x1ef7f4,0x1ef860,0x1ef874,0x1ef88c,0x1ef8ac,0x1ef8f0,0x1ef908):
        print(hex(addr), "w0=", hex(uc.reg_read(UC_ARM64_REG_X0)), "x21=", hex(uc.reg_read(UC_ARM64_REG_X21)))
uc.hook_add(UC_HOOK_CODE, hook2)

RI = H.HEAP + 0x100000
uc.mem_write(RI, b'\xCC'*0xc00)
uc.reg_write(UC_ARM64_REG_SP, H.STACK + 0x80000)
uc.reg_write(UC_ARM64_REG_X29, 0)
uc.reg_write(UC_ARM64_REG_LR, H.SENTINEL)
uc.reg_write(UC_ARM64_REG_X0, 0xffffffff)
uc.reg_write(UC_ARM64_REG_X1, 0x41000000 | 16)      # C0062 movie record
uc.reg_write(UC_ARM64_REG_X2, RI)
uc.reg_write(UC_ARM64_REG_X3, 0)
try: uc.emu_start(SEL, H.SENTINEL, count=8_000_000)
except UcError as e:
    pc = uc.reg_read(UC_ARM64_REG_PC)
    print("EXC:", e, "PC=", hex(pc))
    print("last PCs:", [hex(a) for a in trace[-12:]])
    insn = uc.mem_read(pc,8)
    print("bytes@PC:", bytes(insn).hex())
    for r in (UC_ARM64_REG_X0,UC_ARM64_REG_X1,UC_ARM64_REG_X2,UC_ARM64_REG_X3,UC_ARM64_REG_X19,UC_ARM64_REG_X20,UC_ARM64_REG_X27):
        print("  ", r, hex(uc.reg_read(r)))


print("FINAL rc(x0)=", hex(uc.reg_read(UC_ARM64_REG_X0)))
ri = bytes(uc.mem_read(RI, 0xc00))
print("recordInfo[0:16]=", ri[:16].hex())
print("0x722=",ri[0x722], "0xd0=",ri[0xd0], "0x1d7=",ri[0x1d7], "0x2de=",ri[0x2de], "0x3e5=",ri[0x3e5])
print("0xd1=", ri[0xd1:0xd1+40].split(b'\0')[0])
