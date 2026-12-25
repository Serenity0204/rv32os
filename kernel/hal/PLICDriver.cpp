#include "PLICDriver.hpp"
#include "CSRAccess.hpp"
#include "MMIO.hpp"

PLICDriver::PLICDriver(Addr base) : base(base)
{
}

void PLICDriver::enable(Word source, Word hart)
{
    MMIO::write32(this->base + PLIC_PRIORITY + 4 * source, 1);
    Addr enables = this->base + PLIC_ENABLE + PLIC_ENABLE_STRIDE * hart;
    MMIO::write32(enables, MMIO::read32(enables) | (1u << source));
    MMIO::write32(this->base + PLIC_CONTEXT + PLIC_CONTEXT_STRIDE * hart, 0);
}

Addr PLICDriver::claimRegister() const
{
    return this->base + PLIC_CONTEXT + PLIC_CONTEXT_STRIDE * CSRAccess::read<CSR_MHARTID>() + PLIC_CLAIM;
}

Word PLICDriver::claim()
{
    return MMIO::read32(this->claimRegister());
}

void PLICDriver::complete(Word source)
{
    MMIO::write32(this->claimRegister(), source);
}

DeviceType PLICDriver::getType() const
{
    return DeviceType::PLIC;
}
