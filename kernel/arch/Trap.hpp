#pragma once
#include "TrapFrame.hpp"

// the assembly side of trap handling (boot.S, trap.S) and the kernel functions it calls
extern "C"
{
    // mtvec target (trap.S)
    void trapEntry();
    // restores frame and returns to U-mode at its pc with mret (trap.S)
    [[noreturn]] void trapReturn(TrapFrame* frame);

    // instret when the hart last entered U-mode (written by trapReturn)
    extern uint64_t userEntryInstret;

    // trap from U-mode, the registers and mepc are saved in the current thread's trap frame,
    // userExitInstret is instret when U-mode stopped. returns the trap frame to resume (Kernel::handleTrap)
    TrapFrame* trapHandler(uint64_t userExitInstret);
    // trap taken in M-mode: a kernel bug
    [[noreturn]] void kernelTrapHandler();

    // boot.S calls it once static constructors ran (RV32UMOS.cpp)
    [[noreturn]] void kmain(Word hartid, Addr bootInfo);
}
