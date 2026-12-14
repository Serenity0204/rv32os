#pragma once
#include "Common.hpp"

// written by the simulator at the top of RAM before boot, read by the kernel through PhysMem.
// it sits inside the user frame pool, the kernel copies it before any frame is handed out
const Word BOOTINFO_MAGIC = 0x544F4F42; // "BOOT"
const Word BOOTINFO_FLAG_LOGS = 1u << 0;

struct BootInfo
{
    uint32_t magic;
    uint32_t ramBase;
    uint32_t ramSize;
    uint32_t flags;
    uint32_t numPrograms;
    // NUL terminated program paths on the disk, launched in order
    char names[MAX_PROCESS][MAX_FILE_NAME_LENGTH];
};

const Addr BOOTINFO_ADDR = (MEMORY_BASE + MEMORY_SIZE - sizeof(BootInfo)) & ~static_cast<Addr>(3);
