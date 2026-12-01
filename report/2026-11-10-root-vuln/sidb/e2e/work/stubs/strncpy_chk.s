.text
.global strncpy_chk
strncpy_chk:

    cmp x2, x3
    b.hi 9f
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
9:  brk #0x1234
    ret

