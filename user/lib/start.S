.section .text
.global _start

_start:
    # tp of the main thread points at its data in sync.c
    la tp, mainThreadSelf
    call main
    call exit
    j .