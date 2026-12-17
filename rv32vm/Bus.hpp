#pragma once
#include "Platform.hpp"
#include <cstring>
#include <vector>

static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "RAM access assumes a little-endian host");

// little-endian access to raw bytes
inline Word rawLoad(const Byte* src, std::size_t size)
{
    switch (size)
    {
    case 1:
        return *src;
    case 2:
    {
        uint16_t v;
        std::memcpy(&v, src, 2);
        return v;
    }
    case 4:
    {
        uint32_t v;
        std::memcpy(&v, src, 4);
        return v;
    }
    default:
    {
        Word value = 0;
        for (std::size_t i = 0; i < size; ++i) value |= static_cast<Word>(src[i]) << (i * 8);
        return value;
    }
    }
}

inline void rawStore(Byte* dst, std::size_t size, Word value)
{
    switch (size)
    {
    case 1:
        *dst = static_cast<Byte>(value);
        return;
    case 2:
    {
        uint16_t v = static_cast<uint16_t>(value);
        std::memcpy(dst, &v, 2);
        return;
    }
    case 4:
    {
        uint32_t v = static_cast<uint32_t>(value);
        std::memcpy(dst, &v, 4);
        return;
    }
    default:
        for (std::size_t i = 0; i < size; ++i) dst[i] = static_cast<Byte>(value >> (i * 8));
    }
}

// a device that answers physical accesses, offset is relative to its base on the bus
class BusDevice
{
public:
    virtual ~BusDevice() = default;
    virtual Word load(Addr offset, std::size_t size) = 0;
    virtual void store(Addr offset, std::size_t size, Word value) = 0;
};

// physical address routing, an access no device claims is an access fault
class Bus
{
public:
    Bus() = default;
    ~Bus() = default;

    void map(Addr base, Addr size, BusDevice* device);

    bool load(Addr paddr, std::size_t size, Word& value);
    bool store(Addr paddr, std::size_t size, Word value);

    bool loadSlow(Addr paddr, std::size_t size, Word& value);
    bool storeSlow(Addr paddr, std::size_t size, Word value);

private:
    struct Region
    {
        Addr base;
        Addr size;
        BusDevice* device;
    };

    std::vector<Region> regions;

    // RAM fast path, ramSize 0 means none
    Byte* ram = nullptr;
    Addr ramBase = 0;
    Addr ramSize = 0;

    BusDevice* find(Addr paddr, std::size_t size, Addr& offset);
};

inline bool Bus::load(Addr paddr, std::size_t size, Word& value)
{
    Addr off = paddr - this->ramBase;
    if (off < this->ramSize && size <= this->ramSize - off)
    {
        value = rawLoad(this->ram + off, size);
        return true;
    }
    return this->loadSlow(paddr, size, value);
}

inline bool Bus::store(Addr paddr, std::size_t size, Word value)
{
    Addr off = paddr - this->ramBase;
    if (off < this->ramSize && size <= this->ramSize - off)
    {
        rawStore(this->ram + off, size, value);
        return true;
    }
    return this->storeSlow(paddr, size, value);
}
