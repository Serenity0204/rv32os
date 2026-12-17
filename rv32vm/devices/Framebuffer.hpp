#pragma once
#include "Bus.hpp"
#include "Platform.hpp"
#include <functional>
#include <vector>

// 320x200 XRGB8888 framebuffer: a command DMAs up to one RAM page into VRAM, PRESENT ends a frame
class Framebuffer : public BusDevice
{
public:
    explicit Framebuffer(Bus* bus);
    ~Framebuffer() = default;

    Word load(Addr offset, std::size_t size) override;
    void store(Addr offset, std::size_t size, Word value) override;

    inline const std::vector<Byte>& pixels() const { return this->vram; }
    inline Word width() const { return FB_SCREEN_WIDTH; }
    inline Word height() const { return FB_SCREEN_HEIGHT; }
    inline Word frames() const { return this->frameCount; }
    inline void setPresentCallback(std::function<void()> callback) { this->onPresent = std::move(callback); }

private:
    Bus* bus;
    std::vector<Byte> vram;
    std::function<void()> onPresent;
    Word srcPaddr = 0;
    Word offset = 0;
    Word len = 0;
    Word status = FB_STATUS_OK;
    Word frameCount = 0;

    bool copy();
};
