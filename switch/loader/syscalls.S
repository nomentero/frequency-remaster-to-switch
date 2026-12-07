    .text
    .global svcGetInfo
    .type svcGetInfo, %function
svcGetInfo:
    str x0, [sp, #-16]!
    svc 0x29
    ldr x2, [sp], #16
    str x1, [x2]
    ret
