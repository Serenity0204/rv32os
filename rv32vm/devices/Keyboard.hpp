#pragma once
#include "Bus.hpp"
#include "Platform.hpp"
#include <deque>

// key event FIFO of 64 entries, a full FIFO drops the oldest event
class Keyboard : public BusDevice
{
public:
    Keyboard() = default;
    ~Keyboard() = default;

    Word load(Addr offset, std::size_t size) override;
    void store(Addr offset, std::size_t size, Word value) override;

    void push(Word code, bool pressed);

private:
    std::deque<Word> events;
};
