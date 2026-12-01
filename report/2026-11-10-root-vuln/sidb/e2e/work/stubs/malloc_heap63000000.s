.text
.global malloc_heap63000000
malloc_heap63000000:

    ldr x1, 3f
    ldr x2, [x1]
    add x3, x2, x0
    add x3, x3, #15
    and x3, x3, #0xfffffffffffffff0
    str x3, [x1]
    mov x0, x2
    ret
3:  .quad 1660944384

