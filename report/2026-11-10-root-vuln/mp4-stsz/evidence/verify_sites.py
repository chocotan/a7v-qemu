#!/usr/bin/env python3
"""复核 FINDINGS.md 引用的每条指令的原始编码（读原文件，不依赖反汇编器）。
用法: python3 verify_sites.py <libmpr.so>"""
import sys, hashlib
SITES = [
 # (addr, little-endian word, 反汇编文本)
 (0x2c67f8,0xb4000223,"cbz x3, 0x2c683c        ; F1: payload==0 跳过 count 校验"),
 (0x2c6800,0xd342fc63,"lsr x3, x3, #2"),
 (0x2c6804,0xeb39407f,"cmp x3, w25, uxtw"),
 (0x2c6808,0x54fffc01,"b.ne 0x2c6788"),
 (0x2c6840,0x291666dc,"stp w28, w25, [x22,#176] ; stsz 结果 -> box层对象+0xb0/+0xb4"),
 (0x2974d8,0xf9408044,"ldr x4, [x2,#256]"),
 (0x2974e0,0xb9411845,"ldr w5, [x2,#280]       ; w5 = 总条数 tn+0x118"),
 (0x2974e4,0x34000885,"cbz w5, 0x2975f4        ; 0 -> 0x200"),
 (0x2974e8,0x510006c4,"sub w4, w22, #1"),
 (0x2974ec,0x0b030084,"add w4, w4, w3"),
 (0x2974f0,0x6b0400bf,"cmp w5, w4"),
 (0x2974f4,0x54000843,"b.cc 0x2975fc           ; 越界 -> 0x1000"),
 (0x2974f8,0xb9411053,"ldr w19, [x2,#272]      ; sample_size"),
 (0x2974fc,0x340000b3,"cbz w19, 0x297510"),
 (0x297500,0x9bb67e7a,"umull x26, w19, w22     ; 64 位乘积"),
 (0x297508,0xf900033a,"str x26, [x25]          ; 累加/乘积 -> *out"),
 (0x297570,0xb8404401,"ldr w1, [x0], #4"),
 (0x29757c,0x6b16027f,"cmp w19, w22"),
 (0x297580,0x54fffc22,"b.cs 0x297504"),
 (0x297584,0xb9402e81,"ldr w1, [x20,#44]       ; 缓存块 end"),
 (0x297588,0x0b150263,"add w3, w19, w21"),
 (0x29758c,0x6b03003f,"cmp w1, w3"),
 (0x297590,0x54ffff08,"b.hi 0x297570           ; 逐条复查: idx<end 才读"),
 (0x29505c,0xf100001f,"sub_29505c: 取条数"),
 (0x29506c,0xb9401403,"ldr w3, [x0,#20]        ; cap"),
 (0x295078,0x710fa07f,"cmp w3, #0x3e8"),
 (0x29507c,0x1a843063,"csel w3, w3, w4, cc     ; min(cap,1000)"),
 (0x295088,0x6b04001f,"cmp w0, w4"),
 (0x295090,0x4b010001,"sub w1, w0, w1"),
 (0x295094,0x11000423,"add w3, w1, #1          ; 再夹到 total-idx+1"),
 (0x2950e8,0xf100001f,"sub_2950e8: idx -> 缓冲指针"),
 (0x2950f8,0xb9402803,"ldr w3, [x0,#40]        ; start"),
 (0x2950fc,0x6b01007f,"cmp w3, w1"),
 (0x295100,0x54000208,"b.hi 0x295140           ; start>idx -> 0x200"),
 (0x295104,0xb9402c04,"ldr w4, [x0,#44]        ; end"),
 (0x295108,0x6b01009f,"cmp w4, w1"),
 (0x29510c,0x540001a9,"b.ls 0x295140           ; end<=idx -> 0x200"),
 (0x295124,0x1b037c21,"mul w1, w1, w3          ; (idx+off-start)*stride"),
 (0x294d38,0xf100001f,"sub_294d38: 装块"),
 (0x294d74,0xb9401477,"ldr w23, [x3,#20]       ; cap"),
 (0x294d78,0x6b0202ff,"cmp w23, w2"),
 (0x294d7c,0x54000943,"b.cc 0x294ea4           ; count>cap -> 拒绝"),
 (0x299ba4,0x9ba27c02,"umull x2, w0, w2        ; 缓冲 = cap*stride (64位)"),
 (0x299bac,0x97ffe64a,"bl 0x2934d4             ; alloc"),
 (0x299c18,0xf9001320,"str x0, [x25,#32]       ; reader+0x20 = 缓冲"),
 (0x2a2a24,0x540003a1,"b.ne 0x2a2a98           ; 12字节头短读 -> 0x101"),
 (0x2a2a3c,0x97ffc4a4,"bl 0x293ccc             ; memset(out,0,0x20)"),
 (0x2a2a68,0x91003318,"add x24, x24, #0xc      ; 表偏移 = payload+12"),
 (0x2a2a6c,0xd10032d6,"sub x22, x22, #0xc      ; 剩余字节"),
 (0x2a2a84,0xa906dbf8,"stp x24, x22, [sp,#104] ; out+0x18/+0x20"),
 (0x2a2a88,0x97ffc489,"bl 0x293cac             ; 拷 0x20 到调用者"),
 (0x29f670,0x2a0103e1,"sub_29f664: a1=esize"),
 (0x29f674,0x9ac10800,"udiv x0, x0, x1         ; payload/esize"),
 (0x29f67c,0xeb22401f,"cmp x0, w2, uxtw"),
 (0x29f680,0x9a802020,"csel x0, x1, x0, cs     ; min(payload/esize, 声明count)"),
 (0x29f684,0xb9000060,"str w0, [x3]            ; -> tn+0x118"),
 (0x2ab074,0x35000140,"cbnz w0, 0x2ab09c       ; sample_size!=0 -> 固定尺寸分支"),
 (0x2ab078,0xf9409be0,"ldr x0, [sp,#304]       ; payload 剩余字节"),
 (0x2ab07c,0x91046263,"add x3, x19, #0x118     ; &tn+0x118"),
 (0x2ab080,0x52800081,"mov w1, #4              ; stsz esize=4"),
 (0x2ab084,0x97ffd178,"bl 0x29f664             ; 夹紧"),
 (0x2ab09c,0xb9011a62,"str w2, [x19,#280]      ; 固定尺寸分支: count 直取"),
 (0x299110,0xb9411260,"ldr w0, [x19,#272]      ; sample_size"),
 (0x299118,0xb901d7ff,"str wzr, [sp,#468]      ; sample_size!=0 -> 表条数清 0"),
 (0x2991a8,0xb9411660,"ldr w0, [x19,#276]      ; stz2 field_size"),
 (0x2991b0,0xb901cfe0,"str w0, [sp,#460]       ; esize = field_size>>3"),
 (0x299294,0x528f4640,"mov w0, #0x7a32         ; stz2 类型判断"),
]
def main(p):
    img = open(p,'rb').read()
    print("sha256", hashlib.sha256(img).hexdigest())
    ok=0
    for addr,word,txt in SITES:
        off = addr                   # .text: vaddr == file offset (0x95ec0/0x95ec0)
        got = int.from_bytes(img[off:off+4],'little')
        m = "match" if got==word else "MISMATCH %#010x"%got
        ok += got==word
        print("%#08x %#010x %-8s %s"%(addr,word,m,txt))
    print("%d/%d match"%(ok,len(SITES)))
main(sys.argv[1])
