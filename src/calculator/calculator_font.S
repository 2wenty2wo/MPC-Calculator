/* SPDX-License-Identifier: AGPL-3.0-only */
.section .rodata
.balign 8
.global calculator_font_start
.global calculator_font_end
calculator_font_start:
.incbin "build/deps/jetbrains-mono/JetBrainsMono-Regular.ttf"
calculator_font_end:
.section .note.GNU-stack,"",%progbits
