.text
.global strncpy
strncpy:

    mov x6, #0
1:  cbz x2, 8f
    ldrb w7, [x1, x6]
    strb w7, [x0, x6]
    add x6, x6, #1
    sub x2, x2, #1
    cbnz w7, 1b
2:  cbz x2, 8f
    strb wzr, [x0, x6]
    add x6, x6, #1
    sub x2, x2, #1
    b 2b
8:  ret

