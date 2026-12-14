#pragma once
#include "Bus.hpp"
#include "Common.hpp"
#include <vector>

// RAM on the bus, addresses are offsets from MEMORY_BASE
class Memory : public BusDevice
{
public:
    Memory();
    ~Memory() = default;
    Word load(Addr offset, std::size_t size) override;
    void store(Addr offset, std::size_t size, Word value) override;

    // host side view of the RAM bytes, offset 0 is MEMORY_BASE
    inline Byte* data() { return this->memory.data(); }

private:
    std::vector<Byte> memory;
};
