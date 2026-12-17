#include "Memory.hpp"

Memory::Memory(Addr size)
{
    this->memory.resize(size);
}

Word Memory::load(Addr offset, std::size_t size)
{
    return rawLoad(this->memory.data() + offset, size);
}

void Memory::store(Addr offset, std::size_t size, Word value)
{
    rawStore(this->memory.data() + offset, size, value);
}
