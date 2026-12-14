#pragma once
// HOST-ONLY: the whole file is compiled out of the guest kernel (scripts/compile_kernel.sh skips Host*.cpp)
#ifndef __riscv
#include "Common.hpp"
#include "TrapFrame.hpp"

class Machine;

// host stage stand-in for the future boot.S / trap.S: the kernel runs on the host and the simulated
// hart traps out to it (external trap handling). the only kernel-side code that touches the Machine
class HostTrapGlue
{
public:
    // the HAL reaches the machine through its bus, its CSR API and its RAM bytes
    static void attach(Machine* machine, Byte* ram);

    // runs the hart in U-mode from frame: restores the trap frame and returns from the trap (mret),
    // steps until the next trap, saves the hart into the same trap frame and calls RV32UMOS::handleTrap,
    // which picks the trap frame to resume next. returns once it gets nullptr
    static void run(TrapFrame* frame);

private:
    static Machine* cpu;
};
#endif
