#include "DebugPortDriver.hpp"
#include "MMIO.hpp"

DebugPortDriver::DebugPortDriver(Addr base) : base(base)
{
}

void DebugPortDriver::write(Word channel, const char* text, size_t length)
{
    // one call, one line: the channel and its bytes stay together
    SpinGuard guard(this->lock);
    MMIO::write32(this->base + DEBUGPORT_CHANNEL, channel);
    for (size_t i = 0; i < length; ++i) MMIO::write8(this->base + DEBUGPORT_DATA, static_cast<Byte>(text[i]));
}

DeviceType DebugPortDriver::getType() const
{
    return DeviceType::DebugPort;
}
