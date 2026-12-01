.text
.global fsys_seek_pos63000100
fsys_seek_pos63000100:

    ldr x9, 3f
    str x1, [x9]
    mov w0, #0
    ret
3:  .quad 1660944640

