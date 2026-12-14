#include "DebugPort.hpp"

Word DebugPort::load(Addr offset, std::size_t)
{
    if (offset == DEBUGPORT_CHANNEL) return this->current;
    return 0;
}

void DebugPort::store(Addr offset, std::size_t, Word value)
{
    if (offset == DEBUGPORT_CHANNEL)
    {
        // unknown channels are ignored
        if (value < DEBUG_NUM_CHANNELS) this->current = value;
        return;
    }
    if (offset == DEBUGPORT_DATA) this->channels[this->current].push_back(static_cast<char>(value & 0xFF));
}
