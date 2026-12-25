#include "Keyboard.hpp"
#include "MachineLog.hpp"

Word Keyboard::load(Addr offset, std::size_t)
{
    switch (offset)
    {
    case KBD_STATUS:
        return static_cast<Word>(this->events.size());
    case KBD_DATA:
    {
        if (this->events.empty()) return KBD_EMPTY;
        Word event = this->events.front();
        this->events.pop_front();
        return event;
    }
    default:
        return 0;
    }
}

void Keyboard::store(Addr, std::size_t, Word)
{
}

void Keyboard::push(Word code, bool pressed)
{
    HWLOG("KBD", "key 0x%02x %s", code & 0xFF, pressed ? "down" : "up");
    if (this->events.size() == KBD_FIFO_SIZE) this->events.pop_front();
    this->events.push_back((code & 0xFF) | (pressed ? KBD_PRESSED : 0));
}
