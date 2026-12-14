// HOST-ONLY: the whole file is compiled out of the guest kernel (scripts/compile_kernel.sh skips Host*.cpp)
#ifndef __riscv
#include "HostTrapGlue.hpp"
#include "CsrAccess.hpp"
#include "Machine.hpp"
#include "Mmio.hpp"
#include "PhysMem.hpp"
#include "RV32UMOS.hpp"

Machine* HostTrapGlue::cpu = nullptr;

void HostTrapGlue::attach(Machine* machine, Byte* ram)
{
    HostTrapGlue::cpu = machine;
    Mmio::attach(&machine->getBus());
    CsrAccess::attach(machine);
    PhysMem::attach(ram, MEMORY_BASE, MEMORY_SIZE);
}

void HostTrapGlue::run(TrapFrame* frame)
{
    Machine* hart = HostTrapGlue::cpu;

    // transitional host mode: the host kernel handles every trap instead of mtvec code
    hart->setExternalTrapHandling(true);

    while (frame != nullptr)
    {
        // trap return: registers from the trap frame, mret to its pc (x0 stays 0)
        for (size_t i = 1; i < 32; ++i) hart->writeReg(i, frame->regs[i]);
        hart->writeCSR(CSR_MEPC, frame->pc);
        hart->trapReturn();

        // U-mode until something traps, a retired instruction advances the pc by itself
        uint64_t steps = 0;
        do
        {
            hart->step();
            steps++;
        } while (!hart->hasTrap());
        hart->clearTrap();

        // trap entry: the hart is in M-mode with mepc/mcause/mtval set, save the thread's context
        for (size_t i = 0; i < 32; ++i) frame->regs[i] = hart->readReg(i);
        frame->pc = hart->readCSR(CSR_MEPC);

        frame = RV32UMOS::handleTrap(steps);
    }
}
#endif
