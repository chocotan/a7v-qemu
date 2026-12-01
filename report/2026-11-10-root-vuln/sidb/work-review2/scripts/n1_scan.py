#!/usr/bin/env python3
"""N1: scan sidb region [0x1e9000,0x223000) for allocator/mapping calls (BL to PLT or direct)."""
from mprlib import plt_map, disasm, dyn, data

REGION = (0x1e9000, 0x223000)
ALLOC = {
    "malloc", "calloc", "realloc", "free", "mmap", "munmap", "mremap",
    "posix_memalign", "memalign", "aligned_alloc", "valloc", "pvalloc",
    "brk", "sbrk", "mprotect",
    "_Znwm", "_Znam", "_ZnwmRKSt9nothrow_t", "_ZnamRKSt9nothrow_t",  # operator new
    "_ZdlPv", "_ZdaPv",  # operator delete
    "_ZN4sidb10ReallocateEj",  # sidb::Reallocate
    "_ZN4mpr6memory4MmapEPvjbb",  # mpr::memory::Mmap
    "Fsys_Read", "Fsys_Write", "Fsys_Open", "Fsys_Close", "Fsys_Seek", "Fsys_Flush",
    "__strncpy_chk", "strncpy", "memcpy", "strnlen",
}
# find PLT addresses of interest
plt_of = {}
for a, n in plt_map.items():
    if n in ALLOC:
        plt_of[n] = a

print("== allocator-related PLT stubs ==")
for n, a in sorted(plt_of.items(), key=lambda x: x[1]):
    print(f"  0x{a:x} {n}")

hits = []
for ins_a, m, o, e in disasm(*REGION):
    if m not in ("bl",):
        continue
    if "#0x" in o:
        tgt = int(o.split("#")[1].split(",")[0], 16)
        nm = plt_map.get(tgt)
        if nm in ALLOC:
            hits.append((ins_a, tgt, nm))

print(f"\n== BL to allocator PLT in sidb region {REGION[0]:#x}-{REGION[1]:#x}: {len(hits)} hits ==")
for a, t, n in hits:
    print(f"  0x{a:x} → 0x{t:x} {n}")

# Also: check for any BL landing directly on exported sidb functions (internal direct calls bypass PLT)
print("\n== direct-call targets named sidb::* in dynsym ==")
sidb_syms = {v: k for k, v in dyn.items() if "sidb" in k}
cnt = {}
for ins_a, m, o, e in disasm(*REGION):
    if m == "bl" and "#0x" in o:
        tgt = int(o.split("#")[1].split(",")[0], 16)
        if tgt in sidb_syms:
            cnt.setdefault(sidb_syms[tgt], []).append(hex(ins_a))
for k, v in sorted(cnt.items()):
    print(f"  {k} ← {v}")
