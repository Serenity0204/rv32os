#include "SysConDriver.hpp"
#include "MMIO.hpp"

SysConDriver::SysConDriver(Addr base) : base(base)
{
}

void SysConDriver::powerOff(Word code)
{
    MMIO::write32(this->base, code);
}

void SysConDriver::halt(Word code)
{
    this->powerOff(code);
    // the simulator stops at the poweroff store, a real board would just sleep here
    for (;;) asm volatile("wfi");
}

DeviceType SysConDriver::getType() const
{
    return DeviceType::SysCon;
}
