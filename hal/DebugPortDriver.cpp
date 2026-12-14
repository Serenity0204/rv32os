#include "DebugPortDriver.hpp"
#include "Mmio.hpp"

DebugPortDriver::DebugPortDriver(Addr base) : base(base)
{
}

void DebugPortDriver::write(Word channel, const std::string& text)
{
    Mmio::write32(this->base + DEBUGPORT_CHANNEL, channel);
    for (char c : text) Mmio::write8(this->base + DEBUGPORT_DATA, static_cast<Byte>(c));
}

DeviceType DebugPortDriver::getType() const
{
    return DeviceType::DebugPort;
}
