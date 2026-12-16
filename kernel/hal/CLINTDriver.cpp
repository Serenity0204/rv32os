#include "CLINTDriver.hpp"
#include "CSRAccess.hpp"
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
    Addr cmp = this->base + CLINT_MTIMECMP + 8 * CSRAccess::read<CSR_MHARTID>();
    MMIO::write32(cmp, 0xFFFFFFFF);
    MMIO::write32(cmp + 4, static_cast<Word>(value >> 32));
    MMIO::write32(cmp, static_cast<Word>(value));
}

void CLINTDriver::wakeHart(Word hart)
{
    // low word first: the comparator stays huge until the high word is written
    Addr cmp = this->base + CLINT_MTIMECMP + 8 * hart;
    MMIO::write32(cmp, 0);
    MMIO::write32(cmp + 4, 0);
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
