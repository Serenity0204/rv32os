#include "DebugPortDriver.hpp"
#include "Mmio.hpp"

DebugPortDriver::DebugPortDriver(Addr base) : base(base)
{
}

void DebugPortDriver::write(Word channel, const char* text, size_t length)
{
    Mmio::write32(this->base + DEBUGPORT_CHANNEL, channel);
    for (size_t i = 0; i < length; ++i) Mmio::write8(this->base + DEBUGPORT_DATA, static_cast<Byte>(text[i]));
}

DeviceType DebugPortDriver::getType() const
{
    return DeviceType::DebugPort;
}
