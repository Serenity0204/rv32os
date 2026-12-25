    # Two tiny user programs. To the kernel they are just data: it copies the
    # bytes to USER_BASE of a new process. They only use relative jumps, so
    # they run at any address.
    .section .rodata
    .balign 4

    # Traps into the kernel three times, with some work in between.
    .globl user_ecall_start, user_ecall_end
user_ecall_start:
    li s0, 3
1:
    mv a0, s0
    ecall
    li t0, 30000000 # busy long enough to be preempted
2:
    addi t0, t0, -1
    bnez t0, 2b
    addi s0, s0, -1
    bnez s0, 1b
    unimp # no exit system call yet: die on purpose
user_ecall_end:

    # Tries to read the kernel's memory.
    .globl user_peek_start, user_peek_end
user_peek_start:
    lui t0, 0x80000 # t0 = 0x80000000
    lw t1, 0(t0)
    unimp # not reached
user_peek_end:
