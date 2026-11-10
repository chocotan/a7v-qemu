.text
.align 2
.global display_processor_veneer
.hidden display_processor_veneer
.type display_processor_veneer,%function
display_processor_veneer:
    mov x3, x20
    b display_native_processor
.size display_processor_veneer,.-display_processor_veneer
.global display_free_veneer
.hidden display_free_veneer
.type display_free_veneer,%function
display_free_veneer:
    mov x2, x21
    b display_native_receiver_free
.size display_free_veneer,.-display_free_veneer
.section .note.GNU-stack,"",%progbits
