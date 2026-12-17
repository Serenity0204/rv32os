#pragma once
#include "Platform.hpp"

// written by the simulator at the top of RAM; the kernel copies it before any frame is handed out
const Word BOOTINFO_MAGIC = 0x544F4F42; // "BOOT"
const Word BOOTINFO_FLAG_LOGS = 1u << 0;
const uint32_t BOOTINFO_MAX_PROGRAMS = 8;

struct BootInfo
{
    uint32_t magic;
    uint32_t ramBase;
    uint32_t ramSize;
    uint32_t flags;
    uint32_t numPrograms;
    uint32_t numHarts;
    // NUL terminated program paths on the disk, launched in order
    char names[BOOTINFO_MAX_PROGRAMS][MAX_FILE_NAME_LENGTH];
};

inline Addr bootInfoAddr(Addr ramSize) { return (MEMORY_BASE + ramSize - sizeof(BootInfo)) & ~static_cast<Addr>(3); }
