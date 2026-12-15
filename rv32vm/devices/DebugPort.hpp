#pragma once
#include "Bus.hpp"
#include "Platform.hpp"
#include <string>

// side channel for the kernel's diagnostics: write the channel number, then bytes to DATA
class DebugPort : public BusDevice
{
public:
    DebugPort() = default;
    ~DebugPort() = default;

    Word load(Addr offset, std::size_t size) override;
    void store(Addr offset, std::size_t size, Word value) override;

    inline const std::string& getChannel(Word channel) const { return this->channels[channel]; }

private:
    std::string channels[DEBUG_NUM_CHANNELS];
    Word current = DEBUG_CHANNEL_LOG;
};
