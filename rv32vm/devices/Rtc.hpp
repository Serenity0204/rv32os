#pragma once
#include "Bus.hpp"
#include "Common.hpp"

// real time clock: milliseconds of the host monotonic clock, low 32 bits
class Rtc : public BusDevice
{
public:
    Rtc() = default;
    ~Rtc() = default;

    Word load(Addr offset, std::size_t size) override;
    void store(Addr offset, std::size_t size, Word value) override;
};
