#include "Memory.hpp"

Memory::Memory(Addr size)
{
    this->memory.resize(size);
}

Word Memory::load(Addr offset, std::size_t size)
{
    Word value = 0;
    for (std::size_t i = 0; i < size; ++i)
    {
        Word word = static_cast<Word>(this->memory[offset + i]) << (i * 8);
        value |= word;
    }
    return value;
}

void Memory::store(Addr offset, std::size_t size, Word value)
{
    for (std::size_t i = 0; i < size; ++i)
    {
        Word word = (value >> (i * 8)) & 0xFF;
        this->memory[offset + i] = word;
    }
}
