.text
.global memcmp
memcmp:

    mov x3, #0
1:  cmp x3, x2
    b.hs 7f
    ldrb w4, [x0, x3]
    ldrb w5, [x1, x3]
    cmp w4, w5
    b.ne 6f
    add x3, x3, #1
    b 1b
6:  sub w0, w4, w5
    ret
7:  mov w0, #0
    ret

