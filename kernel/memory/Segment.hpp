#pragma once
#include "Common.hpp"
#include "ELFDefs.hpp"
#include "Vector.hpp"

// for ELF
struct Segment
{
    Addr vaddr;
    size_t memSize;
    size_t fileSize;
    size_t fileOffset;
    uint32_t flags;
};

// whether a thread may start there
inline bool isInExecutableSegment(const klib::Vector<Segment>& segments, Addr addr)
{
    for (const Segment& seg : segments)
    {
        if ((seg.flags & ELF_PF_X) && addr >= seg.vaddr && addr < seg.vaddr + seg.memSize) return true;
    }
    return false;
}