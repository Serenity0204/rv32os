#pragma once
#include "Common.hpp"
#include "Device.hpp"

// frames reach VRAM by DMA from physical RAM, one chunk inside a page per command
class FramebufferDriver : public Device
{
public:
    explicit FramebufferDriver(Addr base);
    ~FramebufferDriver() = default;

    Word width() const;
    Word height() const;
    void copyFromPhys(Word offset, Addr paddr, Word len);
    void present();

    DeviceType getType() const override;

private:
    Addr base;
};
