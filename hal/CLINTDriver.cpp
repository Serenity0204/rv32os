#include "CLINTDriver.hpp"
#include "MMIO.hpp"

CLINTDriver::CLINTDriver(Addr base) : base(base)
{
}

uint64_t CLINTDriver::readTime()
{
    // re-read when the low word wrapped between the two halves
    Word high = 0;
    Word low = 0;
    do
    {
        high = MMIO::read32(this->base + CLINT_MTIMEH);
        low = MMIO::read32(this->base + CLINT_MTIME);
    } while (high != MMIO::read32(this->base + CLINT_MTIMEH));
    return (static_cast<uint64_t>(high) << 32) | low;
}

void CLINTDriver::setTimeCmp(uint64_t value)
{
    // no spurious interrupt while the halves are written: low = max first
    MMIO::write32(this->base + CLINT_MTIMECMP, 0xFFFFFFFF);
    MMIO::write32(this->base + CLINT_MTIMECMPH, static_cast<Word>(value >> 32));
    MMIO::write32(this->base + CLINT_MTIMECMP, static_cast<Word>(value));
}

void CLINTDriver::disarmTimer()
{
    this->setTimeCmp(~0ULL);
}

void CLINTDriver::armTimer(uint64_t delta)
{
    this->setTimeCmp(this->readTime() + delta);
}

DeviceType CLINTDriver::getType() const
{
    return DeviceType::CLINT;
}
