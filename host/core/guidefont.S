// The disc guide's font texture (host/core/make-guidefont.py), in the static data where the GIF
// transfer of host/core/guide.cpp can address it.

    .data
    .balign 16
    .globl g_guideFont
g_guideFont:
    .incbin "guidefont.bin"

    .section .note.GNU-stack, "", @progbits
