#include "DebugPortDriver.hpp"
#include "KernelPanic.hpp"
#include "MMIO.hpp"

// the channel is one for all harts: while one reports a panic, the others stay quiet for good
static void stopIfAnotherPanics()
{
    Word panicking = __atomic_load_n(&panicHart, __ATOMIC_RELAXED);
    while (panicking != 0 && panicking != CSRAccess::read<CSR_MHARTID>() + 1) asm volatile("wfi" ::: "memory");
}

DebugPortDriver::DebugPortDriver(Addr base) : base(base)
{
}

void DebugPortDriver::write(Word channel, const char* text, size_t length)
{
    // one call, one line: the channel and its bytes stay together
    SpinGuard guard(this->lock);
    stopIfAnotherPanics();
    MMIO::write32(this->base + DEBUGPORT_CHANNEL, channel);
    for (size_t i = 0; i < length; ++i)
    {
        stopIfAnotherPanics();
        MMIO::write8(this->base + DEBUGPORT_DATA, static_cast<Byte>(text[i]));
    }
}

DeviceType DebugPortDriver::getType() const
{
    return DeviceType::DebugPort;
}
