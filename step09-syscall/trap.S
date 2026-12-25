    # Every trap (exception or interrupt) starts here: mtvec points to it.
    # It saves all registers as a struct trapframe on the kernel stack.
    #
    # mscratch is the top of the process's kernel stack while in user mode,
    # and 0 while in the kernel.
    .text
    .balign 4
    .globl trap_vector
trap_vector:
    csrrw sp, mscratch, sp # swap the two
    bnez sp, 1f            # from user mode: sp is the kernel stack now
    csrr sp, mscratch      # from the kernel: take the old sp back
1:
    addi sp, sp, -144
    sw ra, 0(sp)
    sw gp, 8(sp)
    sw tp, 12(sp)
    sw t0, 16(sp)
    sw t1, 20(sp)
    sw t2, 24(sp)
    sw s0, 28(sp)
    sw s1, 32(sp)
    sw a0, 36(sp)
    sw a1, 40(sp)
    sw a2, 44(sp)
    sw a3, 48(sp)
    sw a4, 52(sp)
    sw a5, 56(sp)
    sw a6, 60(sp)
    sw a7, 64(sp)
    sw s2, 68(sp)
    sw s3, 72(sp)
    sw s4, 76(sp)
    sw s5, 80(sp)
    sw s6, 84(sp)
    sw s7, 88(sp)
    sw s8, 92(sp)
    sw s9, 96(sp)
    sw s10, 100(sp)
    sw s11, 104(sp)
    sw t3, 108(sp)
    sw t4, 112(sp)
    sw t5, 116(sp)
    sw t6, 120(sp)

    # sp, mepc and mstatus go through t0, which is already saved.
    # In both cases mscratch now holds the interrupted sp.
    csrr t0, mscratch
    sw t0, 4(sp)
    csrw mscratch, zero # we are in the kernel
    csrr t0, mepc
    sw t0, 124(sp)
    csrr t0, mstatus
    sw t0, 128(sp)

    mv a0, sp
    call trap_handler
    mv a0, sp

    # void trap_return(struct trapframe *tf)
    # Continues whatever tf describes. The handler may have changed it.
    .globl trap_return
trap_return:
    mv sp, a0
    lw t0, 124(sp)
    csrw mepc, t0
    lw t0, 128(sp)
    csrw mstatus, t0

    # Going to user mode (MPP = 0)? Then the next trap needs the kernel stack.
    li t1, 0x1800 # MPP
    and t0, t0, t1
    bnez t0, 2f
    addi t0, sp, 144
    csrw mscratch, t0
2:
    lw ra, 0(sp)
    lw gp, 8(sp)
    lw tp, 12(sp)
    lw t0, 16(sp)
    lw t1, 20(sp)
    lw t2, 24(sp)
    lw s0, 28(sp)
    lw s1, 32(sp)
    lw a0, 36(sp)
    lw a1, 40(sp)
    lw a2, 44(sp)
    lw a3, 48(sp)
    lw a4, 52(sp)
    lw a5, 56(sp)
    lw a6, 60(sp)
    lw a7, 64(sp)
    lw s2, 68(sp)
    lw s3, 72(sp)
    lw s4, 76(sp)
    lw s5, 80(sp)
    lw s6, 84(sp)
    lw s7, 88(sp)
    lw s8, 92(sp)
    lw s9, 96(sp)
    lw s10, 100(sp)
    lw s11, 104(sp)
    lw t3, 108(sp)
    lw t4, 112(sp)
    lw t5, 116(sp)
    lw t6, 120(sp)
    lw sp, 4(sp) # last: this gives up the frame
    mret
