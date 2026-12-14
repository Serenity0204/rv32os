#include "RV32UMOS.hpp"
#include "CsrAccess.hpp"
#include "HAL.hpp"
#include "KernelAlias.hpp"
#include "KernelService.hpp"
#include "Logger.hpp"
#include "Mmio.hpp"
#include "PhysMem.hpp"
#include "Stats.hpp"
#include "SystemConfig.hpp"

Kernel* RV32UMOS::kernel = nullptr;
Machine* RV32UMOS::cpu = nullptr;
Byte* RV32UMOS::ram = nullptr;
BootInfo RV32UMOS::bootInfo = {};
static HAL* hal = nullptr;

void RV32UMOS::initMachine()
{
    // host build: the HAL reaches the machine through its bus, its CSR API and its RAM bytes
    Mmio::attach(&RV32UMOS::cpu->getBus());
    CsrAccess::attach(RV32UMOS::cpu);
    PhysMem::attach(RV32UMOS::ram, MEMORY_BASE, MEMORY_SIZE);

    // drivers for the devices on the bus
    // (preemption comes from the CLINT timer interrupt, no host timers or signals)
    hal = new HAL();
    hal->attachCpu(RV32UMOS::cpu);
    hal->registerDevice(new DiskImpl(BLOCKDEV_BASE, DMA_BUFFER_BASE));
    hal->registerDevice(new SysConDriver(SYSCON_BASE));
    hal->registerDevice(new UartDriver(UART_BASE));
    hal->registerDevice(new ClintDriver(CLINT_BASE));
    hal->registerDevice(new RtcDriver(RTC_BASE));
    hal->registerDevice(new DebugPortDriver(DEBUGPORT_BASE));

    // logs and stats leave the kernel through the debug port
    DebugPortDriver* debugPort = hal->getDevice<DebugPortDriver>(DeviceType::DebugPort);
    Logger::getInstance().attach(debugPort);
    STATS.attach(debugPort);
}

void RV32UMOS::readBootInfo()
{
    // BootInfo sits in the frame pool: copy it before any frame is handed out
    PhysMem::copyOut(BOOTINFO_ADDR, &RV32UMOS::bootInfo, sizeof(BootInfo));
    if (RV32UMOS::bootInfo.magic != BOOTINFO_MAGIC)
    {
        RV32UMOS::bootInfo.numPrograms = 0;
        RV32UMOS::bootInfo.flags = 0;
        return;
    }
    if (RV32UMOS::bootInfo.numPrograms > static_cast<uint32_t>(MAX_PROCESS)) RV32UMOS::bootInfo.numPrograms = MAX_PROCESS;

    // logs are only collected with -logs
    Logger::getInstance().setEnabled(RV32UMOS::bootInfo.flags & BOOTINFO_FLAG_LOGS);
}

void RV32UMOS::init(Machine* machine, Byte* memory)
{
    RV32UMOS::cpu = machine;
    RV32UMOS::ram = memory;
    RV32UMOS::initMachine();
    RV32UMOS::readBootInfo();
    RV32UMOS::kernel = new Kernel();
    Kernel::initKernelSubsystem(RV32UMOS::kernel, hal);
}

void RV32UMOS::destroy()
{
    Kernel::destroyKernelSubsystem(RV32UMOS::kernel);
    delete RV32UMOS::kernel;
    RV32UMOS::kernel = nullptr;

    Logger::getInstance().attach(nullptr);
    STATS.attach(nullptr);
    delete hal;
    hal = nullptr;
}

void RV32UMOS::reset()
{
    RV32UMOS::destroy();
    RV32UMOS::init(RV32UMOS::cpu, RV32UMOS::ram);
}

bool RV32UMOS::loadApplication(const std::string& filename)
{
    return K_PROC_MANAGER->createProcess(filename);
}

bool RV32UMOS::loadBootPrograms()
{
    for (uint32_t i = 0; i < RV32UMOS::bootInfo.numPrograms; ++i)
    {
        char* name = RV32UMOS::bootInfo.names[i];
        name[MAX_FILE_NAME_LENGTH - 1] = '\0';
        if (RV32UMOS::loadApplication(name)) continue;

        // on the console, like any other kernel message meant for the user
        std::string msg = "Create Process with filename: " + std::string(name) + " failed.\n";
        UART_HAL->write(reinterpret_cast<const Byte*>(msg.data()), msg.size());
        SYSCON_HAL->powerOff(1);
        return false;
    }
    return true;
}

void RV32UMOS::shutdown()
{
    // stats on the debug port, then the machine stops
    STATS.printSummary();
    SYSCON_HAL->powerOff(0);
}

void RV32UMOS::start()
{
    bool hasReady = !K_PROC_MANAGER->activeThreads.empty();
    if (!hasReady)
    {
        LOG(KERNEL, WARNING, "No READY processes.");
        RV32UMOS::shutdown();
        return;
    }

    // transitional host mode: the host kernel handles every trap instead of mtvec code,
    // user threads run in U-mode (mret with MPP = U, the scheduler sets the pc)
    CPU_HAL->setExternalTrapHandling(true);
    CsrAccess::write<CSR_MSTATUS>(CsrAccess::read<CSR_MSTATUS>() & ~MSTATUS_MPP);
    CPU_HAL->trapReturn();

    // preemption: the CLINT interrupts U-mode once per quantum (M-mode interrupts are always on in U-mode)
    CsrAccess::write<CSR_MIE>(MIP_MTIP);
    CLINT_HAL->armTimer(SCHED_QUANTUM_INSTRUCTIONS);

    LOG(KERNEL, INFO, "rv32umos Booting...");
    LOG(KERNEL, INFO, "Simulation started...");
    K_SCHEDULER->preempt();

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

        if (!CPU_HAL->hasTrap()) continue;

        // traps and interrupts: the CPU is in M-mode with mepc/mcause/mtval set
        CPU_HAL->clearTrap();
        Word cause = CsrAccess::read<CSR_MCAUSE>();
        Word tval = CsrAccess::read<CSR_MTVAL>();
        bool timerExpired = false;

        switch (cause)
        {
        case CAUSE_MACHINE_TIMER_INT:
            // end of the quantum, mepc is the next instruction to run
            RV32UMOS::kernel->handleTimerInterrupt();
            timerExpired = true;
            break;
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

        if (self->getState() != ThreadState::RUNNING || timerExpired) K_SCHEDULER->preempt();
    }

    RV32UMOS::shutdown();
}
