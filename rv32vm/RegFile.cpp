#include "RegFile.hpp"

RegFile::RegFile()
{
    this->reset();
}

void RegFile::reset()
{
    this->regs.fill(0);
}
