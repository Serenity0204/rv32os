#pragma once
#include "Common.hpp"
#include "ElfDefs.hpp"
#include "HashMap.hpp"

struct PTE
{
public:
    Addr ppn = 0;
    bool valid = false;
    bool referenced = false;
    bool dirty = false;
    bool swapped = false;

    // permission bits
    bool canRead = false;
    bool canWrite = false;
    bool canExecute = false;

public:
    static void setPTEFlagsFromElf(PTE& pte, uint32_t flags)
    {
        pte.canRead = (flags & ELF_PF_R);
        pte.canWrite = (flags & ELF_PF_W);
        pte.canExecute = (flags & ELF_PF_X);
    }
};

using PageTable = klib::HashMap<Addr, PTE>;