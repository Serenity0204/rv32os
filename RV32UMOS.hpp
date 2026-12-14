#pragma once
#include "BootInfo.hpp"
#include "Kernel.hpp"
#include "String.hpp"
#include "TrapFrame.hpp"

class RV32UMOS
{
private:
    static BootInfo bootInfo;
    static void initMachine();
    static void readBootInfo();
    static void shutdown();

public:
    RV32UMOS() = default;
    ~RV32UMOS() = default;
    RV32UMOS(const RV32UMOS&) = delete;
    RV32UMOS& operator=(const RV32UMOS&) = delete;

    // the OS lifecycle (host stage: HostTrapGlue::attach connects the HAL to the machine first)
    static void init();
    static void destroy();
    static void reset();
    static bool loadApplication(const klib::String& filename);
    // the programs named in BootInfo; on failure the machine is powered off with exit code 1
    static bool loadBootPrograms();
    static void start();

    // trap from U-mode, the current thread's trap frame holds its registers and pc (mepc).
    // userSteps: instructions stepped in U-mode since the last trap return, the trapping one included.
    // returns the trap frame to resume, nullptr once every thread terminated (or nothing can run)
    static TrapFrame* handleTrap(uint64_t userSteps);

private:
    // trap frame of the RUNNING thread to resume, switching away from a thread that cannot run;
    // nullptr when every thread terminated or nothing can run
    static TrapFrame* resumeFrame();
};
