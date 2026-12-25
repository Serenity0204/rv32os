#include "FramebufferDriver.hpp"
#include "Format.hpp"
#include "KernelPanic.hpp"
#include "MMIO.hpp"

FramebufferDriver::FramebufferDriver(Addr base) : base(base)
{
}

Word FramebufferDriver::width() const
{
    return MMIO::read32(this->base + FB_WIDTH);
}

Word FramebufferDriver::height() const
{
    return MMIO::read32(this->base + FB_HEIGHT);
}

void FramebufferDriver::copyFromPhys(Word offset, Addr paddr, Word len)
{
    this->lock.acquire();
    MMIO::write32(this->base + FB_SRC_PADDR, paddr);
    MMIO::write32(this->base + FB_OFFSET, offset);
    MMIO::write32(this->base + FB_LEN, len);
    // synchronous: the command is done when the store returns
    MMIO::write32(this->base + FB_CMD, FB_CMD_COPY);
    Word status = MMIO::read32(this->base + FB_STATUS);
    this->lock.release();
    if (status != FB_STATUS_OK) PANIC("Framebuffer error at offset " + klib::toString(offset));
}

void FramebufferDriver::present()
{
    MMIO::write32(this->base + FB_CMD, FB_CMD_PRESENT);
}

DeviceType FramebufferDriver::getType() const
{
    return DeviceType::Framebuffer;
}
