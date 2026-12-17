#pragma once
#include "Bus.hpp"
#include "Platform.hpp"
#include <vector>

class Memory : public BusDevice
{
public:
    explicit Memory(Addr size = MEMORY_SIZE);
    ~Memory() = default;
    Word load(Addr offset, std::size_t size) override;
    void store(Addr offset, std::size_t size, Word value) override;

    inline Byte* data() { return this->memory.data(); }

private:
    std::vector<Byte> memory;
};
