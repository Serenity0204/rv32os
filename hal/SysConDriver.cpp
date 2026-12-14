#include "SysConDriver.hpp"
#include "Mmio.hpp"
#ifndef __riscv
#include <cstdlib>
#endif

SysConDriver::SysConDriver(Addr base) : base(base)
{
}

void SysConDriver::powerOff(Word code)
{
    Mmio::write32(this->base, code);
}

void SysConDriver::halt(Word code)
{
    this->powerOff(code);
#ifdef __riscv
    for (;;) asm volatile("wfi");
#else
    // host build: the kernel runs on the simulator's own stack, stopping the machine ends the process
    // (the simulator flushes its devices at exit)
    std::exit(static_cast<int>(code));
#endif
}

DeviceType SysConDriver::getType() const
{
    return DeviceType::SysCon;
}
