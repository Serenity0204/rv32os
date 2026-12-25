#pragma once
#include "Common.hpp"
#include "FileHandleInterface.hpp"

// a private mapping made by mmap: whole pages from start up to end
struct MappedArea
{
    Addr start;
    Addr end;
    Word prot; // PROT_ bits
    // the area holds a reference; nullptr: anonymous memory
    FileHandleInterface* file;
    // position in the file of the byte at start
    size_t offset;
};
