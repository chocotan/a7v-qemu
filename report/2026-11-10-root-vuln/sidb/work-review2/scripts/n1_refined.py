#!/usr/bin/env python3
"""N1 refined: strict region filter + sidb function inventory + mremap/Reallocate checks."""
from mprlib import plt_map, disasm, dyn, data, secs

R0, R1 = 0x1e9000, 0x223000
POOL_ALLOC = {"malloc", "calloc", "realloc", "mmap", "munmap", "mremap", "posix_memalign",
              "memalign", "aligned_alloc", "valloc", "pvalloc", "brk", "sbrk", "mprotect",
              "_ZN4sidb10ReallocateEj", "_ZN4mpr6memory4MmapEPvjbb"}
inv = {v: k for k, v in plt_map.items()}

print("== mremap/brk/sbrak imported? ==")
for n in ("mremap", "brk", "sbrk", "mprotect", "mmap", "munmap", "posix_memalign", "memalign", "aligned_alloc"):
    loc = f"PLT 0x{inv[n]:x}" if n in inv else "NOT IMPORTED"
    print(f"  {n}: {loc}")

print("\n== strict sidb-region allocator calls ==")
for ins_a, m, o, e in disasm(R0, R1 - R0):
    if m == "bl" and "#0x" in o:
        tgt = int(o.split("#")[1].split(",")[0], 16)
        nm = plt_map.get(tgt)
        if nm in POOL_ALLOC:
            print(f"  0x{ins_a:x} → {nm}")

print("\n== posix_memalign callers, whole library ==")
pm = inv["posix_memalign"]
for ins_a, m, o, e in disasm(0x8c840, 0x40e6e8 - 0x8c840):
    if m == "bl" and "#0x" in o:
        if int(o.split("#")[1].split(",")[0], 16) == pm:
            print(f"  0x{ins_a:x}")

print("\n== sidb:: exported functions (dynsym) address range ==")
sf = sorted((v, k) for k, v in dyn.items() if k.startswith("_ZN4sidb") or k.startswith("_ZNK4sidb"))
if sf:
    print(f"  count={len(sf)}  min=0x{sf[0][0]:x} ({sf[0][1][:60]})  max=0x{sf[-1][0]:x} ({sf[-1][1][:60]})")
    lo = min(v for v, k in sf); hi = max(v for v, k in sf)
    print(f"  range [0x{lo:x}, 0x{hi:x})")
    # which exported sidb funcs fall OUTSIDE [0x1e9000,0x223000]
    out = [(hex(v), k[:70]) for v, k in sf if not (R0 <= v < R1)]
    print(f"  exported outside region: {len(out)}")
    for a, k in out[:20]:
        print(f"    {a} {k}")

print("\n== sidb::Reallocate defined here? callers? ==")
print(f"  defined in dynsym: {'_ZN4sidb10ReallocateEj' in dyn} (0x{dyn.get('_ZN4sidb10ReallocateEj', 0):x})")
ra = inv.get("_ZN4sidb10ReallocateEj")
if ra:
    cnt = 0
    for ins_a, m, o, e in disasm(0x8c840, 0x40e6e8 - 0x8c840):
        if m == "bl" and "#0x" in o and int(o.split("#")[1].split(",")[0], 16) == ra:
            print(f"  caller 0x{ins_a:x}"); cnt += 1
    print(f"  total callers: {cnt}")
