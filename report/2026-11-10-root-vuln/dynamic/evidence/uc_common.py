#!/usr/bin/env python3
"""Shared Unicorn harness scaffolding for the libmpr.so HEIF overflow geometry runs.

只读使用 libmpr.so：整个 ELF 的 PT_LOAD 按链接地址映射进 unicorn，函数体原指令执行，
外部依赖（日志/锁/memset/解析子函数）用 AArch64 汇编 trampoline 替换，替换点全部记录。
"""
import os
import subprocess

from unicorn import (Uc, UC_ARCH_ARM64, UC_MODE_ARM, UC_HOOK_MEM_WRITE,
                     UC_HOOK_CODE, UC_PROT_ALL)
from unicorn.arm64_const import *
from elftools.elf.elffile import ELFFile

HERE = os.path.dirname(os.path.abspath(__file__))
STUB_DIR = os.path.join(HERE, "stubs")

TRAMP_BASE = 0x60000000      # trampoline / stub page (RWX)
GUARD_ADDR = 0x60100000      # __stack_chk_guard storage
OBJ_BASE = 0x60200000        # fake objects / string blob
STACK_BASE = 0x7000000000
SENTINEL = 0x6FFF0000        # "return to caller" address; emulation stops here
TRAP_STACKCHK = 0x6FFF1000   # __stack_chk_fail trampoline target


def asm(name, defs=None, rebuild=False):
    """Assemble stubs/<name>.s -> bytes (aarch64-linux-gnu-as + objcopy)."""
    src = os.path.join(STUB_DIR, name + ".s")
    suffix = "" if not defs else "_" + "_".join("%s=%s" % kv for kv in sorted(defs.items()))
    obj = os.path.join(STUB_DIR, name + suffix + ".o")
    binf = os.path.join(STUB_DIR, name + suffix + ".bin")
    if rebuild or not os.path.exists(binf):
        args = ["aarch64-linux-gnu-as", "-o", obj]
        if defs:
            args += ["--defsym=%s=%s" % (k, v) for k, v in defs.items()]
        args.append(src)
        subprocess.run(args, check=True)
        subprocess.run(["aarch64-linux-gnu-objcopy", "-O", "binary",
                        "-j", ".text", obj, binf], check=True)
    with open(binf, "rb") as f:
        return f.read()


def load_elf(uc, path, write_data=True):
    """Map every PT_LOAD at its link address and copy file contents."""
    segs = []
    with open(path, "rb") as f:
        elf = ELFFile(f)
        for ph in elf.iter_segments():
            if ph["p_type"] != "PT_LOAD":
                continue
            vaddr = ph["p_vaddr"]
            memsz = ph["p_memsz"]
            filesz = ph["p_filesz"]
            base = vaddr & ~0xFFF
            size = ((vaddr + memsz + 0xFFF) & ~0xFFF) - base
            uc.mem_map(base, size, UC_PROT_ALL)
            if write_data:
                data = ph.data()[:filesz]
                if data:
                    uc.mem_write(vaddr, data)
            segs.append({"vaddr": vaddr, "memsz": memsz, "filesz": filesz,
                         "base": base, "size": size})
    return segs


def setup_pages(uc, stack_size):
    uc.mem_map(TRAMP_BASE, 0x10000, UC_PROT_ALL)
    uc.mem_map(GUARD_ADDR, 0x1000, UC_PROT_ALL)
    uc.mem_map(OBJ_BASE, 0x40000, UC_PROT_ALL)
    uc.mem_map(STACK_BASE, stack_size, UC_PROT_ALL)


def patch_abs_branch(uc, addr, target):
    """Overwrite 16 bytes at addr (a PLT entry) with: ldr x16,#8 ; br x16 ; .quad target"""
    uc.mem_write(addr, b"\x50\x00\x00\x58" + b"\x00\x02\x1f\xd6" +
                 int(target).to_bytes(8, "little"))


def write_stub(uc, addr, code):
    """Place raw stub code at addr and jump there from addr-4? No: code is placed AT addr."""
    uc.mem_write(addr, code)


class WriteLog:
    """Records every write that lands inside [lo, hi) with the faulting PC."""

    def __init__(self, uc, lo, hi, max_events=400000):
        self.uc = uc
        self.lo = lo
        self.hi = hi
        self.events = []
        self.total_events = 0
        self.dropped = 0
        self.max_events = max_events
        self.outside = []          # writes elsewhere in the tracked stack window
        uc.hook_add(UC_HOOK_MEM_WRITE, self._cb, begin=lo, end=hi)

    def _cb(self, uc, access, address, size, value, user_data):
        self.total_events += 1
        if len(self.events) < self.max_events:
            self.events.append((address, size, value, uc.reg_read(UC_ARM64_REG_PC)))
        else:
            self.dropped += 1
        return True

    def summary(self, base, events=None):
        events = self.events if events is None else events
        if not events:
            return {"events": 0, "bytes_written_distinct": 0,
                    "max_end_off": None, "min_off": None}
        lo = min(e[0] for e in events)
        hi = max(e[0] + e[1] for e in events)
        covered = bytearray(hi - base)
        for a, s, v, pc in events:
            for i in range(s):
                covered[a - base + i] = 1
        return {
            "events": len(events),
            "events_recorded": len(events),
            "events_dropped": self.dropped,
            "bytes_written_distinct": sum(covered),
            "min_off": lo - base,
            "max_end_off": hi - base,
            "span": hi - lo,
        }


def hexdump(uc, addr, n, width=16):
    data = bytes(uc.mem_read(addr, n))
    out = []
    for i in range(0, len(data), width):
        chunk = data[i:i + width]
        out.append("%08x  %-*s  %s" % (addr + i, width * 3,
                                       " ".join("%02x" % b for b in chunk),
                                       "".join(chr(b) if 32 <= b < 127 else "." for b in chunk)))
    return "\n".join(out)
