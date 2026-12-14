#pragma once
#include "Kernel.hpp"

// hardware abstraction layer
#define K_HAL Kernel::getHal()

// core OS components
#define K_PROC_MANAGER Kernel::getProcManager()
#define K_SCHEDULER Kernel::getScheduler()
#define K_SYSCALLS Kernel::getSyscalls()
#define K_VMM Kernel::getVmm()
#define K_SWAP Kernel::getSwap()
#define K_PMM Kernel::getPmm()

// filesystem related
#define K_PRP Kernel::getPageReplacementPolicy()
#define K_VFS Kernel::getVfs()
