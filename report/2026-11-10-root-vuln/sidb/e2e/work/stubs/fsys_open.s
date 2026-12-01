.text
.global fsys_open
fsys_open:

    mov x9, #0x7f01
    str x9, [x1]
    mov w0, #0
    ret

