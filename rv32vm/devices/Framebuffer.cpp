#include "Framebuffer.hpp"
#include "MachineLog.hpp"

Framebuffer::Framebuffer(Bus* bus) : bus(bus), vram(static_cast<std::size_t>(FB_SCREEN_WIDTH) * FB_SCREEN_HEIGHT * 4)
{
}

Word Framebuffer::load(Addr reg, std::size_t)
{
    switch (reg)
    {
    case FB_WIDTH:
        return FB_SCREEN_WIDTH;
    case FB_HEIGHT:
        return FB_SCREEN_HEIGHT;
    case FB_FORMAT:
        return FB_FORMAT_XRGB8888;
    case FB_SRC_PADDR:
        return this->srcPaddr;
    case FB_OFFSET:
        return this->offset;
    case FB_LEN:
        return this->len;
    case FB_STATUS:
        return this->status;
    case FB_FRAMES:
        return this->frameCount;
    default:
        return 0;
    }
}

void Framebuffer::store(Addr reg, std::size_t, Word value)
{
    switch (reg)
    {
    case FB_SRC_PADDR:
        this->srcPaddr = value;
        break;
    case FB_OFFSET:
        this->offset = value;
        break;
    case FB_LEN:
        this->len = value;
        break;
    case FB_CMD:
        if (value == FB_CMD_COPY)
        {
            this->status = this->copy() ? FB_STATUS_OK : FB_STATUS_ERROR;
        }
        else if (value == FB_CMD_PRESENT)
        {
            ++this->frameCount;
            HWLOG("FB", "frame %u presented", this->frameCount);
            if (this->onPresent) this->onPresent();
        }
        else
        {
            this->status = FB_STATUS_ERROR;
        }
        break;
    default:
        break;
    }
}

bool Framebuffer::copy()
{
    // the chunk is at most 4096 bytes and stays inside one page of RAM
    if (this->len == 0 || this->len > 4096) return false;
    if (static_cast<std::size_t>(this->offset) + this->len > this->vram.size()) return false;
    if ((this->srcPaddr & 0xFFF) + this->len > 4096) return false;

    // a source outside RAM fails the command (part of the chunk may be moved)
    for (Word i = 0; i < this->len; ++i)
    {
        Word value = 0;
        if (!this->bus->load(this->srcPaddr + i, 1, value)) return false;
        this->vram[this->offset + i] = static_cast<Byte>(value);
    }
    return true;
}
