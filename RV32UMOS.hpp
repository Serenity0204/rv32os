#pragma once
#include "BootInfo.hpp"
#include "Kernel.hpp"
#include "String.hpp"

// the kernel's boot path: kmain (boot.S) -> init -> loadBootPrograms -> start, which enters U-mode for good.
// from then on the kernel only runs in Kernel::handleTrap
class RV32UMOS
{
private:
    static BootInfo bootInfo;
    static void initMachine();
    static void readBootInfo(Addr bootInfoAddr);

public:
    RV32UMOS() = delete;

    // drivers, BootInfo (copied before any frame is handed out), kernel subsystems and the mounted filesystem
    static void init(Addr bootInfoAddr);
    static bool loadApplication(const klib::String& filename);
    // the programs named in BootInfo; on failure the machine is powered off with exit code 1
    static void loadBootPrograms();
    // arms the timer and returns to U-mode in the first thread, never comes back
    [[noreturn]] static void start();
};
