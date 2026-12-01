.text
.global strnlen
strnlen:

    mov x2, #0
1:  cmp x2, x1
    b.hs 8f
    ldrb w3, [x0, x2]
    cbz w3, 8f
    add x2, x2, #1
    b 1b
8:  mov x0, x2
    ret

