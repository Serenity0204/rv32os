#pragma once

#include "Platform.hpp"
#include <array>
#include <cassert>

#include <cstddef>

class RegFile
{
public:
    RegFile();
    ~RegFile() = default;
    Word read(std::size_t index) const
    {
        assert(index < 32);
        return regs[index];
    }

    void write(std::size_t index, Word value)
    {
        assert(index < 32);
        // RISC-V: x0 is hard-wired to zero
        if (index == 0) return;
        regs[index] = value;
    }

    Word operator[](std::size_t index) const { return read(index); }
    void reset();

private:
    std::array<Word, 32> regs;
};
