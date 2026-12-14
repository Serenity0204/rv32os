#pragma once
#include "BootInfo.hpp"
#include "Kernel.hpp"

class RV32UMOS
{
private:
    static Kernel* kernel;
    static Machine* cpu;
    static Byte* ram;
    static BootInfo bootInfo;
    static void initMachine();
    static void readBootInfo();
    static void shutdown();

public:
    RV32UMOS() = default;
    ~RV32UMOS() = default;
    RV32UMOS(const RV32UMOS&) = delete;
    RV32UMOS& operator=(const RV32UMOS&) = delete;

    // the OS lifecycle (host stage: the kernel drives the machine's hart and reaches its RAM bytes directly)
    static void init(Machine* machine, Byte* memory);
    static void destroy();
    static void reset();
    static bool loadApplication(const std::string& filename);
    // the programs named in BootInfo; on failure the machine is powered off with exit code 1
    static bool loadBootPrograms();
    static void start();
};
