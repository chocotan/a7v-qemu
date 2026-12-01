.text
.global memcpy
memcpy:

    mov x3, x0
    mov x4, #0
1:  cmp x4, x2
    b.hs 2f
    ldrb w5, [x1, x4]
    strb w5, [x3, x4]
    add x4, x4, #1
    b 1b
2:  mov x0, x3
    ret

