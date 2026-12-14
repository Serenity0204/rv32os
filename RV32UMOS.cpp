#include "RV32UMOS.hpp"
#include "CsrAccess.hpp"
#include "Format.hpp"
#include "HAL.hpp"
#include "KernelAlias.hpp"
#include "Logger.hpp"
#include "PhysMem.hpp"
#include "Stats.hpp"
#include "SystemConfig.hpp"
#ifndef __riscv
#include "HostTrapGlue.hpp"
#endif

BootInfo RV32UMOS::bootInfo = {};
static HAL* hal = nullptr;

// kprintf goes to the console
static void consoleSink(const char* text, size_t length)
{
    UART_HAL->write(reinterpret_cast<const Byte*>(text), length);
}

void RV32UMOS::initMachine()
{
    // drivers for the devices on the bus
    // (preemption comes from the CLINT timer interrupt, no host timers or signals)
    hal = new HAL();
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

void RV32UMOS::init()
{
    RV32UMOS::initMachine();
    RV32UMOS::readBootInfo();
    Kernel::initKernelSubsystem(hal);
    // the kernel's own messages for the user go to the console (K_HAL is set now)
    klib::setPrintSink(consoleSink);
}

void RV32UMOS::destroy()
{
    klib::setPrintSink(nullptr);
    Kernel::destroyKernelSubsystem();

    Logger::getInstance().attach(nullptr);
    STATS.attach(nullptr);
    delete hal;
    hal = nullptr;
}

void RV32UMOS::reset()
{
    RV32UMOS::destroy();
    RV32UMOS::init();
}

bool RV32UMOS::loadApplication(const klib::String& filename)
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
        klib::kprintf("Create Process with filename: %s failed.\n", name);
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

    // user threads run in U-mode: the trap return is an mret with MPP = U to the current trap frame's pc
    CsrAccess::write<CSR_MSTATUS>(CsrAccess::read<CSR_MSTATUS>() & ~MSTATUS_MPP);

    // preemption: the CLINT interrupts U-mode once per quantum (M-mode interrupts are always on in U-mode)
    CsrAccess::write<CSR_MIE>(MIP_MTIP);
    CLINT_HAL->armTimer(SCHED_QUANTUM_INSTRUCTIONS);

    LOG(KERNEL, INFO, "rv32umos Booting...");
    LOG(KERNEL, INFO, "Simulation started...");
    K_SCHEDULER->preempt();

#ifndef __riscv
    // host stage: the glue runs the hart in U-mode and hands every trap to handleTrap until it returns nullptr
    // (the guest kernel enters U-mode with mret and traps through mtvec instead)
    HostTrapGlue::run(RV32UMOS::resumeFrame());
#endif

    RV32UMOS::shutdown();
}

TrapFrame* RV32UMOS::handleTrap(uint64_t userSteps)
{
    // CPU usage: the stepped instructions belong to the thread that ran them
    Thread* self = K_PROC_MANAGER->getCurrentThread();
    self->getProcess()->addInstructions(userSteps);
    STATS.addInstructions(userSteps);

    // traps and interrupts: the CPU is in M-mode with mcause/mtval set, mepc is in the trap frame
    Word cause = CsrAccess::read<CSR_MCAUSE>();
    Word tval = CsrAccess::read<CSR_MTVAL>();
    bool timerExpired = false;

    switch (cause)
    {
    case CAUSE_MACHINE_TIMER_INT:
        // end of the quantum, the trap frame's pc is the next instruction to run
        Kernel::handleTimerInterrupt();
        timerExpired = true;
        break;
    case CAUSE_ECALL_FROM_U:
        // Syscall handler advances the trap frame's pc as needed.
        Kernel::handleSyscall(static_cast<SyscallID>(self->getTrapFrame().regs[17])); // a7
        break;
    case CAUSE_INSTR_PAGE_FAULT:
        Kernel::handlePageFault(tval, AccessType::Execute);
        break;
    case CAUSE_LOAD_PAGE_FAULT:
        Kernel::handlePageFault(tval, AccessType::Read);
        break;
    case CAUSE_STORE_PAGE_FAULT:
        Kernel::handlePageFault(tval, AccessType::Write);
        break;
    default:
        // illegal instruction, misaligned, access fault, ebreak: the process dies, not the simulator
        Kernel::handleFatalTrap(cause, tval);
        break;
    }

    // back to U-mode at the trap frame's pc: retries a faulting instruction, or the instruction after an ecall.
    // a killed or blocked thread is switched away, its trap frame keeps where it stopped
    if (self->getState() != ThreadState::RUNNING || timerExpired) K_SCHEDULER->preempt();
    return RV32UMOS::resumeFrame();
}

TrapFrame* RV32UMOS::resumeFrame()
{
    if (K_SCHEDULER->checkAllTerminated()) return nullptr;

    if (K_PROC_MANAGER->currentThreadIndex == -1 ||
        K_PROC_MANAGER->getCurrentThread()->getState() != ThreadState::RUNNING)
    {
        K_SCHEDULER->preempt();
        if (K_SCHEDULER->checkAllTerminated()) return nullptr;
        if (K_PROC_MANAGER->currentThreadIndex == -1 ||
            K_PROC_MANAGER->getCurrentThread()->getState() != ThreadState::RUNNING)
        {
            LOG(SCHEDULER, ERROR, "Stall: current thread not runnable and no READY thread.");
            return nullptr;
        }
    }
    return &K_PROC_MANAGER->getCurrentThread()->getTrapFrame();
}
