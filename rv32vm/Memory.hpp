#pragma once
#include "Bus.hpp"
#include "Common.hpp"
#include "Device.hpp"
#include <vector>

// RAM on the bus, addresses are offsets from MEMORY_BASE
class Memory : public Device, public BusDevice
{
public:
    Memory();
    ~Memory() = default;
    Word load(Addr offset, std::size_t size) override;
    void store(Addr offset, std::size_t size, Word value) override;

    DeviceType getType() const override;

private:
    std::vector<Byte> memory;
};
