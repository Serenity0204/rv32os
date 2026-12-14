#include "RV32UMOS.hpp"
#include "CsrAccess.hpp"
#include "Format.hpp"
#include "HAL.hpp"
#include "KernelAlias.hpp"
#include "Logger.hpp"
#include "PhysMem.hpp"
#include "Stats.hpp"
#include "SystemConfig.hpp"
#include "Trap.hpp"

BootInfo RV32UMOS::bootInfo = {};
static HAL* hal = nullptr;

// the physical page the block driver DMAs through, in the kernel image
alignas(BLOCK_SIZE) static Byte dmaBuffer[BLOCK_SIZE];

extern "C" void kmain(Word, Addr bootInfo)
{
    RV32UMOS::init(bootInfo);
    RV32UMOS::loadBootPrograms();
    RV32UMOS::start();
}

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
    hal->registerDevice(new DiskImpl(BLOCKDEV_BASE, reinterpret_cast<Addr>(dmaBuffer)));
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

void RV32UMOS::readBootInfo(Addr bootInfoAddr)
{
    // BootInfo sits in the frame pool: copy it before any frame is handed out
    PhysMem::copyOut(bootInfoAddr, &RV32UMOS::bootInfo, sizeof(BootInfo));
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

void RV32UMOS::init(Addr bootInfoAddr)
{
    RV32UMOS::initMachine();
    RV32UMOS::readBootInfo(bootInfoAddr);
    Kernel::initKernelSubsystem(hal);
    // the kernel's own messages for the user go to the console (K_HAL is set now)
    klib::setPrintSink(consoleSink);
}

bool RV32UMOS::loadApplication(const klib::String& filename)
{
    return K_PROC_MANAGER->createProcess(filename);
}

void RV32UMOS::loadBootPrograms()
{
    for (uint32_t i = 0; i < RV32UMOS::bootInfo.numPrograms; ++i)
    {
        char* name = RV32UMOS::bootInfo.names[i];
        name[MAX_FILE_NAME_LENGTH - 1] = '\0';
        if (RV32UMOS::loadApplication(name)) continue;

        // on the console, like any other kernel message meant for the user
        klib::kprintf("Create Process with filename: %s failed.\n", name);
        SYSCON_HAL->halt(1);
    }
}

void RV32UMOS::start()
{
    bool hasReady = !K_PROC_MANAGER->activeThreads.empty();
    if (!hasReady)
    {
        LOG(KERNEL, WARNING, "No READY processes.");
        Kernel::shutdown();
    }

    // user threads run in U-mode: the trap return is an mret with MPP = U to the current trap frame's pc
    CsrAccess::write<CSR_MSTATUS>(CsrAccess::read<CSR_MSTATUS>() & ~MSTATUS_MPP);

    // preemption (CLINT) and console input (UART, enabled per reader) interrupt U-mode (M-mode interrupts are
    // always on in U-mode, the kernel itself runs with mstatus.MIE = 0)
    CsrAccess::write<CSR_MIE>(MIP_MTIP | MIP_MEIP);

    LOG(KERNEL, INFO, "rv32umos Booting...");
    LOG(KERNEL, INFO, "Simulation started...");
    K_SCHEDULER->preempt();

    // the first trap return (and quantum), every later one ends a trap in trap.S
    trapReturn(Kernel::enterUser(true));
}
