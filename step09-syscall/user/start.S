    # The kernel starts a program here, with sp at the top of the stack.
    .section .text.start
    .globl _start
_start:
    call main
    call exit # main's return value is already in a0
