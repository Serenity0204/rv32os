#pragma once
#include "Common.hpp"
#include <vector>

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

    // return false on access fault
    bool load(Addr paddr, std::size_t size, Word& value);
    bool store(Addr paddr, std::size_t size, Word value);

private:
    struct Region
    {
        Addr base;
        Addr size;
        BusDevice* device;
    };

    std::vector<Region> regions;

    BusDevice* find(Addr paddr, std::size_t size, Addr& offset);
};
