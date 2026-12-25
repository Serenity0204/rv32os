#include "CSRAccess.hpp"
#include "DeviceTree.hpp"
#include "Format.hpp"
#include "HAL.hpp"
#include "Kernel.hpp"
#include "KernelAlias.hpp"
#include "KernelPanic.hpp"
#include "Logger.hpp"
#include "Stats.hpp"
#include "SystemConfig.hpp"
#include "Trap.hpp"

// the kernel's boot path: kmain (boot.S) -> init -> loadBootPrograms -> start, which stays in the scheduler loop.
static_assert(MAX_BOOT_PROGRAMS <= static_cast<size_t>(MAX_PROCESS), "the machine hands over more programs than the kernel has process slots");

// from the device tree
static Addr ramSize = MEMORY_SIZE;
static Word numHarts = 1;
static klib::String programs[MAX_PROCESS];
static int numPrograms = 0;
static HAL* hal = nullptr;

static void consoleSink(const char* text, size_t length)
{
    UART_HAL->write(reinterpret_cast<const Byte*>(text), length);
}

static void initMachine()
{
    hal = new HAL();
    hal->registerDevice(new PLICDriver(DeviceTree::baseOf("riscv,plic0")));
    hal->registerDevice(new BlockDriver(DeviceTree::baseOf("rv32os,blockdev"), DeviceTree::interruptOf("rv32os,blockdev")));
    hal->registerDevice(new SysConDriver(DeviceTree::baseOf("rv32os,syscon")));
    hal->registerDevice(new UARTDriver(DeviceTree::baseOf("ns16550a"), DeviceTree::interruptOf("ns16550a")));
    hal->registerDevice(new CLINTDriver(DeviceTree::baseOf("riscv,clint0")));
    hal->registerDevice(new RTCDriver(DeviceTree::baseOf("rv32os,rtc"), DeviceTree::interruptOf("rv32os,rtc")));
    hal->registerDevice(new DebugPortDriver(DeviceTree::baseOf("rv32os,debugport")));
    hal->registerDevice(new FramebufferDriver(DeviceTree::baseOf("rv32os,framebuffer")));
    hal->registerDevice(new KeyboardDriver(DeviceTree::baseOf("rv32os,keyboard")));

    DebugPortDriver* debugPort = hal->getDevice<DebugPortDriver>(DeviceType::DebugPort);
    Logger::getInstance().attach(debugPort);
    STATS.attach(debugPort);
}

static void readDeviceTree()
{
    Addr ramBase = 0;
    Addr size = 0;
    if (DeviceTree::memory(ramBase, size) && size >= MEMORY_SIZE && size <= MEMORY_MAX_SIZE) ramSize = size;

    numHarts = static_cast<Word>(DeviceTree::countCpus());
    if (numHarts < 1) numHarts = 1;
    if (numHarts > MAX_HARTS) numHarts = MAX_HARTS;

    Logger::getInstance().setEnabled(DeviceTree::hasChosen("rv32os,logs"));
    LOG(KERNEL, INFO, "rv32os Booting...");

    // the tree sits in the frame pool: copy the program list before any frame is handed out
    while (numPrograms < MAX_PROCESS)
    {
        const char* name = DeviceTree::chosenString("rv32os,programs", static_cast<size_t>(numPrograms));
        if (name == nullptr) break;
        programs[numPrograms++] = name;
    }
    LOG(KERNEL, INFO, "Device tree: " + klib::toString(ramSize / (1024 * 1024)) + " MB of RAM, " + klib::toString(numHarts) + " hart(s)");
}

static void init(Addr deviceTree)
{
    // without the tree there is no console to report it on
    if (!DeviceTree::attach(deviceTree))
    {
        while (true) asm volatile("wfi");
    }
    initMachine();
    readDeviceTree();
    Kernel::initKernelSubsystem(hal, ramSize);
    Kernel::setNumHarts(numHarts);
    klib::setPrintSink(consoleSink);
}

static void loadBootPrograms()
{
    for (int i = 0; i < numPrograms; ++i)
    {
        if (K_PROC_MANAGER->createProcess(programs[i])) continue;

        klib::kprintf("Create Process with filename: %s failed.\n", programs[i].c_str());
        SYSCON_HAL->halt(1);
    }
}

// each device interrupts one hart, taken in turn
static void routeInterrupts()
{
    const Word sources[] = {DISK_HAL->getInterrupt(), UART_HAL->getInterrupt(), RTC_HAL->getInterrupt()};
    static const char* const names[] = {"disk", "UART", "RTC"};
    Word hart = 0;
    for (size_t i = 0; i < 3; ++i)
    {
        Word source = sources[i];
        PLIC_HAL->enable(source, hart);
        LOG(IRQ, INFO, "Interrupt " + klib::toString(source) + " (" + names[i] + ") routed to hart " + klib::toString(hart));
        hart = (hart + 1) % numHarts;
    }
}

[[noreturn]] static void start()
{
    if (!K_SCHEDULER->hasReady())
    {
        LOG(SCHEDULER, WARNING, "No READY processes.");
        Kernel::shutdown(0);
    }

    CSRAccess::write<CSR_MSTATUS>(CSRAccess::read<CSR_MSTATUS>() & ~MSTATUS_MPP);

    // M-mode interrupts are always on in U-mode; the kernel itself runs with mstatus.MIE = 0
    CSRAccess::write<CSR_MIE>(MIP_MTIP | MIP_MEIP);
    routeInterrupts();

    if (numHarts > 1)
    {
        __atomic_store_n(&smpRelease, 1, __ATOMIC_RELEASE);
        for (Word h = 1; h < numHarts; ++h) CLINT_HAL->wakeHart(h);
    }
    Kernel::endQuantum();
    LOG(KERNEL, INFO, "Hart 0 enters the scheduler");
    K_SCHEDULER->run();
}

extern "C" void kmain(Word, Addr deviceTree)
{
    init(deviceTree);
    loadBootPrograms();
    start();
}

extern "C" void ksecondary(Word hart)
{
    CSRAccess::write<CSR_MSTATUS>(CSRAccess::read<CSR_MSTATUS>() & ~MSTATUS_MPP);

    CSRAccess::write<CSR_MIE>(MIP_MTIP | MIP_MEIP);

    Kernel::endQuantum();
    LOG(KERNEL, INFO, "Hart " + klib::toString(hart) + " enters the scheduler");
    K_SCHEDULER->run();
}
