#include "BootInfo.hpp"
#include "CSRAccess.hpp"
#include "Format.hpp"
#include "HAL.hpp"
#include "Kernel.hpp"
#include "KernelAlias.hpp"
#include "KernelPanic.hpp"
#include "Logger.hpp"
#include "PhysMem.hpp"
#include "Stats.hpp"
#include "SystemConfig.hpp"
#include "Trap.hpp"

// the kernel's boot path: kmain (boot.S) -> init -> loadBootPrograms -> start, which enters U-mode for good.
static_assert(BOOTINFO_MAX_PROGRAMS <= static_cast<uint32_t>(MAX_PROCESS), "BootInfo holds more programs than the kernel has process slots");

static BootInfo bootInfo = {};
static HAL* hal = nullptr;

alignas(BLOCK_SIZE) static Byte dmaBuffer[BLOCK_SIZE];

static void consoleSink(const char* text, size_t length)
{
    UART_HAL->write(reinterpret_cast<const Byte*>(text), length);
}

static void initMachine()
{
    hal = new HAL();
    hal->registerDevice(new BlockDriver(BLOCKDEV_BASE, reinterpret_cast<Addr>(dmaBuffer)));
    hal->registerDevice(new SysConDriver(SYSCON_BASE));
    hal->registerDevice(new UARTDriver(UART_BASE));
    hal->registerDevice(new CLINTDriver(CLINT_BASE));
    hal->registerDevice(new RTCDriver(RTC_BASE));
    hal->registerDevice(new DebugPortDriver(DEBUGPORT_BASE));
    hal->registerDevice(new FramebufferDriver(FB_BASE));
    hal->registerDevice(new KeyboardDriver(KBD_BASE));

    DebugPortDriver* debugPort = hal->getDevice<DebugPortDriver>(DeviceType::DebugPort);
    Logger::getInstance().attach(debugPort);
    STATS.attach(debugPort);
}

static void readBootInfo(Addr bootInfoAddr)
{
    // BootInfo sits in the frame pool: copy it before any frame is handed out
    PhysMem::copyOut(bootInfoAddr, &bootInfo, sizeof(BootInfo));
    if (bootInfo.magic != BOOTINFO_MAGIC)
    {
        bootInfo.numPrograms = 0;
        bootInfo.flags = 0;
        bootInfo.numHarts = 1;
        bootInfo.ramSize = MEMORY_SIZE;
        return;
    }
    if (bootInfo.numPrograms > static_cast<uint32_t>(MAX_PROCESS)) bootInfo.numPrograms = MAX_PROCESS;

    if (bootInfo.ramSize < MEMORY_SIZE || bootInfo.ramSize > MEMORY_MAX_SIZE) bootInfo.ramSize = MEMORY_SIZE;
    if (bootInfo.numHarts < 1) bootInfo.numHarts = 1;
    if (bootInfo.numHarts > MAX_HARTS) bootInfo.numHarts = MAX_HARTS;

    Logger::getInstance().setEnabled(bootInfo.flags & BOOTINFO_FLAG_LOGS);
}

static void init(Addr bootInfoAddr)
{
    initMachine();
    readBootInfo(bootInfoAddr);
    Kernel::initKernelSubsystem(hal, bootInfo.ramSize);
    Kernel::setNumHarts(bootInfo.numHarts);
    klib::setPrintSink(consoleSink);
}

static void loadBootPrograms()
{
    for (uint32_t i = 0; i < bootInfo.numPrograms; ++i)
    {
        char* name = bootInfo.names[i];
        name[MAX_FILE_NAME_LENGTH - 1] = '\0';
        if (K_PROC_MANAGER->createProcess(name)) continue;

        klib::kprintf("Create Process with filename: %s failed.\n", name);
        SYSCON_HAL->halt(1);
    }
}

[[noreturn]] static void start()
{
    bool hasReady = !K_PROC_MANAGER->activeThreads.empty();
    if (!hasReady)
    {
        LOG(KERNEL, WARNING, "No READY processes.");
        Kernel::shutdown(0);
    }

    CSRAccess::write<CSR_MSTATUS>(CSRAccess::read<CSR_MSTATUS>() & ~MSTATUS_MPP);

    // M-mode interrupts are always on in U-mode; the kernel itself runs with mstatus.MIE = 0
    CSRAccess::write<CSR_MIE>(MIP_MTIP | MIP_MEIP);

    LOG(KERNEL, INFO, "rv32os Booting...");
    LOG(KERNEL, INFO, "Simulation started...");

    if (bootInfo.numHarts > 1)
    {
        __atomic_store_n(&smpRelease, 1, __ATOMIC_RELEASE);
        for (Word h = 1; h < bootInfo.numHarts; ++h) CLINT_HAL->wakeHart(h);
    }
    K_SCHEDULER->preempt();

    TrapFrame* frame = Kernel::enterUser(true);
    Kernel::unlock();
    trapReturn(frame);
}

extern "C" void kmain(Word, Addr bootInfoAddr)
{
    Kernel::lock();
    init(bootInfoAddr);
    loadBootPrograms();
    start();
}

extern "C" void ksecondary(Word)
{
    CSRAccess::write<CSR_MSTATUS>(CSRAccess::read<CSR_MSTATUS>() & ~MSTATUS_MPP);

    // the UART interrupt goes to hart 0 only
    CSRAccess::write<CSR_MIE>(MIP_MTIP);
    CLINT_HAL->disarmTimer();

    Kernel::lock();
    TrapFrame* frame = Kernel::enterUser(true);
    Kernel::unlock();
    trapReturn(frame);
}
