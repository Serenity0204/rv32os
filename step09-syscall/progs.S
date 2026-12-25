    # The user programs, built from user/ and copied into the kernel image.
    .section .rodata

    .macro program name
    .balign 4
    .globl prog_\name\()_start, prog_\name\()_end
prog_\name\()_start:
    .incbin "\name\().elf"
prog_\name\()_end:
    .endm

    program hello
    program sleeper
    program badptr
