.section .text
.global _start

_start:
    # tp of the main thread points at its data in sync.c
    la tp, mainThreadSelf
    call main
    call exit
    j .

# a signal handler returns here
.global sigreturnTrampoline
sigreturnTrampoline:
    li a7, 36 # SYS_SIGRETURN
    ecall
