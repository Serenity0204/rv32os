#include "ClintDriver.hpp"
#include "Mmio.hpp"

ClintDriver::ClintDriver(Addr base) : base(base)
{
}

uint64_t ClintDriver::readTime()
{
    // re-read when the low word wrapped between the two halves
    Word high = 0;
    Word low = 0;
    do
    {
        high = Mmio::read32(this->base + CLINT_MTIMEH);
        low = Mmio::read32(this->base + CLINT_MTIME);
    } while (high != Mmio::read32(this->base + CLINT_MTIMEH));
    return (static_cast<uint64_t>(high) << 32) | low;
}

void ClintDriver::setTimeCmp(uint64_t value)
{
    // no spurious interrupt while the halves are written: low = max first
    Mmio::write32(this->base + CLINT_MTIMECMP, 0xFFFFFFFF);
    Mmio::write32(this->base + CLINT_MTIMECMPH, static_cast<Word>(value >> 32));
    Mmio::write32(this->base + CLINT_MTIMECMP, static_cast<Word>(value));
}

void ClintDriver::disarmTimer()
{
    this->setTimeCmp(~0ULL);
}

void ClintDriver::armTimer(uint64_t delta)
{
    this->setTimeCmp(this->readTime() + delta);
}

DeviceType ClintDriver::getType() const
{
    return DeviceType::Clint;
}
