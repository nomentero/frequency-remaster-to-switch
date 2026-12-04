    .section .rodata
    .balign 8
    .global payloadStart
    .global payloadEnd
payloadStart:
    .incbin "payload.bin"
payloadEnd:

// int callOnStack(entry, host, stackTop)
    .text
    .balign 4
    .global callOnStack
    .type callOnStack, %function
callOnStack:
    stp x29, x30, [sp, #-32]!
    mov x29, sp
    str x19, [sp, #16]
    mov x19, sp
    mov sp, x2
    mov x3, x0
    mov x0, x1
    blr x3
    mov sp, x19
    ldr x19, [sp, #16]
    ldp x29, x30, [sp], #32
    ret
