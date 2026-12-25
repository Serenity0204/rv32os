#include "SysCon.hpp"
#include "MachineLog.hpp"

Word SysCon::load(Addr, std::size_t)
{
    return 0;
}

void SysCon::store(Addr offset, std::size_t, Word value)
{
    if (offset != 0) return;
    this->poweredOff = true;
    this->exitCode = value;
    HWLOG("SYSCON", "power off, exit code %u", value);
}
