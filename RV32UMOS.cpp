#include "RV32UMOS.hpp"
#include "HAL.hpp"
#include "KernelAlias.hpp"
#include "KernelService.hpp"
#include "Logger.hpp"
#include "Stats.hpp"
#include "SysCon.hpp"
#include "SystemConfig.hpp"

Kernel* RV32UMOS::kernel = nullptr;
static HAL* hal = nullptr;

void RV32UMOS::initMachine()
{
    // init HAL and devices (no host timer / interrupt devices;
    // preemption is driven synchronously by instruction quantum)
    hal = new HAL();
    Memory* memory = new Memory();
    SysCon* sysCon = new SysCon();
    Machine* cpu = new Machine();
    DiskInterface* disk = new DiskImpl(NUM_DISK_BLOCKS);

    // physical address map
    cpu->getBus().map(MEMORY_BASE, MEMORY_SIZE, memory);
    cpu->getBus().map(SYSCON_BASE, SYSCON_SIZE, sysCon);

    // register devices to HAL device map
    hal->registerDevice(memory);
    hal->registerDevice(sysCon);
    hal->registerDevice(cpu);
    hal->registerDevice(disk);
}

void RV32UMOS::init()
{
    RV32UMOS::initMachine();
    RV32UMOS::kernel = new Kernel();
    Kernel::initKernelSubsystem(RV32UMOS::kernel, hal);
}

void RV32UMOS::destroy()
{
    Kernel::destroyKernelSubsystem(RV32UMOS::kernel);
    delete RV32UMOS::kernel;
    RV32UMOS::kernel = nullptr;
}

void RV32UMOS::reset()
{
    RV32UMOS::destroy();
    RV32UMOS::init();
}

bool RV32UMOS::loadApplication(const std::string& filename)
{
    return K_PROC_MANAGER->createProcess(filename);
}

void RV32UMOS::start()
{
    bool hasReady = !K_PROC_MANAGER->activeThreads.empty();
    if (!hasReady)
    {
        LOG(KERNEL, WARNING, "No READY processes.");
        return;
    }

    // transitional host mode: the host kernel handles every trap instead of mtvec code,
    // user threads run in U-mode (mret with MPP = U, the scheduler sets the pc)
    CPU_HAL->setExternalTrapHandling(true);
    CPU_HAL->writeCSR(CSR_MSTATUS, CPU_HAL->readCSR(CSR_MSTATUS) & ~MSTATUS_MPP);
    CPU_HAL->trapReturn();

    LOG(KERNEL, INFO, "rv32umos Booting...");
    LOG(KERNEL, INFO, "Simulation started...");
    K_SCHEDULER->preempt();

    uint64_t ticks = 0;
    while (!K_SCHEDULER->checkAllTerminated())
    {
        if (K_PROC_MANAGER->currentThreadIndex == -1 ||
            K_PROC_MANAGER->getCurrentThread()->getState() != ThreadState::RUNNING)
        {
            K_SCHEDULER->preempt();
            if (K_SCHEDULER->checkAllTerminated()) break;
            if (K_PROC_MANAGER->currentThreadIndex == -1 ||
                K_PROC_MANAGER->getCurrentThread()->getState() != ThreadState::RUNNING)
            {
                LOG(SCHEDULER, ERROR, "Stall: current thread not runnable and no READY thread.");
                break;
            }
            continue;
        }

        Thread* self = K_PROC_MANAGER->getCurrentThread();
        self->getProcess()->incrementInstruction();
        STATS.incInstructions();
        // a retired instruction advances the pc by itself
        CPU_HAL->step();
        ticks++;

        // traps: the CPU is in M-mode with mepc/mcause/mtval set
        if (CPU_HAL->hasTrap())
        {
            CPU_HAL->clearTrap();
            Word cause = CPU_HAL->readCSR(CSR_MCAUSE);
            Word tval = CPU_HAL->readCSR(CSR_MTVAL);

            switch (cause)
            {
            case CAUSE_ECALL_FROM_U:
                // Syscall handler advances mepc as needed.
                RV32UMOS::kernel->handleSyscall(static_cast<SyscallID>(CPU_HAL->readReg(17)));
                break;
            case CAUSE_INSTR_PAGE_FAULT:
                RV32UMOS::kernel->handlePageFault(tval, AccessType::Execute);
                break;
            case CAUSE_LOAD_PAGE_FAULT:
                RV32UMOS::kernel->handlePageFault(tval, AccessType::Read);
                break;
            case CAUSE_STORE_PAGE_FAULT:
                RV32UMOS::kernel->handlePageFault(tval, AccessType::Write);
                break;
            default:
                // illegal instruction, misaligned, access fault, ebreak: the process dies, not the simulator
                RV32UMOS::kernel->handleFatalTrap(cause, tval);
                break;
            }

            // back to U-mode at mepc: retries a faulting instruction, or the instruction after an ecall.
            // a killed or blocked thread is switched away below, its saved pc is mepc
            CPU_HAL->trapReturn();

            if (self->getState() != ThreadState::RUNNING)
                K_SCHEDULER->preempt();
            else if (ticks % SCHED_QUANTUM_INSTRUCTIONS == 0)
                K_SCHEDULER->preempt();
            continue;
        }

        if (ticks % SCHED_QUANTUM_INSTRUCTIONS == 0) K_SCHEDULER->preempt();
    }
}
