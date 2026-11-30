/* SPDX-License-Identifier: AGPL-3.0-only */
.section .rodata
.balign 8
.global calculator_splash_start
.global calculator_splash_end
calculator_splash_start:
.incbin "build/assets/sampleboot.png"
calculator_splash_end:
.section .note.GNU-stack,"",%progbits
