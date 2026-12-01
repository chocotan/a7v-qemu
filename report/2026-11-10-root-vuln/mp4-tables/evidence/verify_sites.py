#!/usr/bin/env python3
"""Re-read the exact instruction words cited in FINDINGS.md (read-only).
Usage: python3 verify_sites.py <libmpr.so>
Prints VA, raw word, and the expected word; exits 1 on any mismatch.
"""
import sys, struct
from elftools.elf.elffile import ELFFile

EXPECT = [
    # (va, raw word, note)
    (0x2c6a68, 0x528c6de1, "mov w1,#0x636f      ; 'stco' low half"),
    (0x2c6a78, 0x5286c681, "mov w1,#0x3634      ; 'co64' low half"),
    (0x2c6aa8, 0x5280009a, "mov w26,#4          ; stco element size"),
    (0x2c6b4c, 0x5280011a, "mov w26,#8          ; co64 element size"),
    (0x2c6af0, 0x5ac00842, "rev  w2,w2          ; entry_count -> host"),
    (0x2c6af4, 0x9ac10803, "udiv x3,x0,x1       ; payload / elemsize"),
    (0x2c6af8, 0x9b018060, "msub x0,x3,x1,x0    ; payload % elemsize"),
    (0x2c6afc, 0xb5fffc60, "cbnz x0,err         ; remainder must be 0"),
    (0x2c6b00, 0xeb22407f, "cmp  x3,w2,uxtw     ; derived == declared count"),
    (0x2c6b04, 0x54fffc21, "b.ne err"),
    (0x2c67f0, 0xf240047f, "tst  x3,#3          ; stsz payload 4-aligned"),
    (0x2c67f8, 0xb4000223, "cbz  x3,0x2c683c    ; payload==0 -> SKIP count check"),
    (0x2c6800, 0xd342fc63, "lsr  x3,x3,#2"),
    (0x2c6804, 0xeb39407f, "cmp  x3,w25,uxtw    ; payload/4 == sample_count"),
    (0x2c6808, 0x54fffc01, "b.ne err"),
    (0x2c683c, 0x5ac008fc, "rev  w28,w7         ; sample_size -> host"),
    (0x2c6840, 0x291666dc, "stp  w28,w25,[x22,#176]"),
    (0x2974e8, 0x510006c4, "sub  w4,w22,#1"),
    (0x2974ec, 0x0b030084, "add  w4,w4,w3       ; (count-1)+start, 32-bit"),
    (0x2974f0, 0x6b0400bf, "cmp  w5,w4"),
    (0x2974f4, 0x54000843, "b.cc err            ; sample_count < last index"),
    (0x297500, 0x9bb67e7a, "umull x26,w19,w22   ; 64-bit size product"),
    (0x297584, 0xb9402e81, "ldr  w1,[x20,#44]   ; cached chunk entry count"),
    (0x29758c, 0x6b03003f, "cmp  w1,w3"),
    (0x297590, 0x54ffff08, "b.hi 0x297570       ; only read while idx < chunk n"),
    (0x2afd54, 0xd2800802, "mov  x2,#0x40       ; avcC dest struct = 64 bytes"),
    (0x2afe2c, 0xd2800602, "mov  x2,#0x30       ; hvcC dest struct = 48 bytes"),
    (0x2aa144, 0xd2801702, "mov  x2,#0xb8       ; trak object = 184 bytes"),
    (0x2c1214, 0x1b187ee2, "mul  w2,w23,w24     ; chunk bytes = cap*elemsize (32-bit)"),
]

def main():
    p = sys.argv[1]
    e = ELFFile(open(p, 'rb'))
    tx = e.get_section_by_name('.text')
    tb, base = tx.data(), tx['sh_addr']
    bad = 0
    for va, want, note in EXPECT:
        got = struct.unpack_from('<I', tb, va - base)[0]
        ok = (got == want)
        bad += (not ok)
        print(f"{'OK ' if ok else 'BAD'} {va:#08x} {got:#010x}  {note}")
    print(f"\n{len(EXPECT)-bad}/{len(EXPECT)} match")
    return 1 if bad else 0

if __name__ == '__main__':
    sys.exit(main())
