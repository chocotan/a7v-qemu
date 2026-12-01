from unicorn import *
from unicorn.arm64_const import *
uc = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
uc.mem_map(0x1000, 0x1000)
uc.mem_write(0x1000, b"\x00\x00\x20\xd4")  # brk #0
hit=[]
def intr(uc, intno, ud):
    hit.append(intno); uc.emu_stop(); return True
uc.hook_add(UC_HOOK_INTR, intr)
try:
    uc.emu_start(0x1000, 0x2000)
    print("stopped normally")
except UcError as e:
    print("uc error", e)
print("intr hits:", hit, "pc=%#x" % uc.reg_read(UC_ARM64_REG_PC))
