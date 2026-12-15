#pragma once
#include "Bus.hpp"
#include "Platform.hpp"

// real time clock: milliseconds of the host monotonic clock, low 32 bits
class RTC : public BusDevice
{
public:
    RTC() = default;
    ~RTC() = default;

    Word load(Addr offset, std::size_t size) override;
    void store(Addr offset, std::size_t size, Word value) override;
};
