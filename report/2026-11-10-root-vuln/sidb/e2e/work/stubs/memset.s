.text
.global memset
memset:

    mov x3, x0
    and x5, x1, #0xff
    mov x6, #0x0101010101010101
    mul x5, x5, x6
    mov x4, #0
1:  add x7, x4, #8
    cmp x7, x2
    b.hi 2f
    str x5, [x3, x4]
    add x4, x4, #8
    b 1b
2:  cmp x4, x2
    b.hs 8f
    strb w1, [x3, x4]
    add x4, x4, #1
    b 2b
8:  ret

