#pragma once
#include "DebugPortDriver.hpp"
#include "Format.hpp"
#include "String.hpp"
#include "Vector.hpp"
#include <cstdint>

class Stats
{
private:
    struct ProcessStat
    {
        int pid;
        klib::String name;
        uint64_t instr;
    };

public:
    static Stats& getInstance()
    {
        return instance;
    }

    inline void addInstructions(uint64_t count) { this->totalInstructions += count; }
    inline void incContextSwitches() { this->totalContextSwitches++; }
    inline void incPageFaults() { this->totalPageFaults++; }
    inline void incSyscalls() { this->totalSyscalls++; }
    inline void incDiskReads() { this->totalDiskReads++; }
    inline void incDiskWrites() { this->totalDiskWrites++; }
    inline void incAllocatedFrames() { this->totalAllocatedFrames++; }
    inline void incSwapIns() { this->totalSwapIns++; }
    inline void incSwapOuts() { this->totalSwapOuts++; }

    // CPU usage per process
    inline void recordProcessStats(int pid, const klib::String& name, uint64_t instr) { this->processStats.push_back({pid, name, instr}); }

    inline void attach(DebugPortDriver* debugPort) { this->port = debugPort; }

    inline void printSummary()
    {
        klib::String out;
        out += "\n============================================\n";
        out += "            MACHINE STATISTICS              \n";
        out += "============================================\n";

        printMetric(out, "User Instructions", this->totalInstructions);
        printMetric(out, "Total Syscalls", this->totalSyscalls);
        printMetric(out, "Total Page Faults", this->totalPageFaults);
        printMetric(out, "Total Page Swap Ins", this->totalSwapIns);
        printMetric(out, "Total Page Swap Outs", this->totalSwapOuts);
        printMetric(out, "Context Switches", this->totalContextSwitches);
        printMetric(out, "Disk Reads (4KB)", this->totalDiskReads);
        printMetric(out, "Disk Writes (4KB)", this->totalDiskWrites);
        printMetric(out, "Physical Frames Used", this->totalAllocatedFrames);

        out += "--------------------------------------------\n";

        // faults per 100 instructions with 4 decimals, in units of 1/10000 percent
        uint64_t pagingRate = Stats::scaledPercent(this->totalPageFaults, this->totalInstructions, 10000);
        out += klib::format(" Paging Rate: %llu.%04llu%% (Faults/Instr)\n", static_cast<unsigned long long>(pagingRate / 10000), static_cast<unsigned long long>(pagingRate % 10000));

        out += "============================================\n";
        if (this->port != nullptr) this->port->write(DEBUG_CHANNEL_SUMMARY, out);
        this->generateProcessData();
    }

    inline void reset()
    {
        this->totalInstructions = 0;
        this->totalContextSwitches = 0;
        this->totalPageFaults = 0;
        this->totalSyscalls = 0;
        this->totalDiskReads = 0;
        this->totalDiskWrites = 0;
        this->totalAllocatedFrames = 0;
        this->totalSwapIns = 0;
        this->totalSwapOuts = 0;
    }

private:
    Stats() = default;

    uint64_t totalInstructions = 0;
    uint64_t totalContextSwitches = 0;
    uint64_t totalPageFaults = 0;
    uint64_t totalSyscalls = 0;
    uint64_t totalDiskReads = 0;
    uint64_t totalDiskWrites = 0;
    uint64_t totalAllocatedFrames = 0;
    uint64_t totalSwapIns = 0;
    uint64_t totalSwapOuts = 0;

    DebugPortDriver* port = nullptr;

    inline void printMetric(klib::String& out, const char* label, uint64_t value)
    {
        out += klib::format("%-25s: %10llu\n", label, static_cast<unsigned long long>(value));
    }

    // part / total * 100 in units of 1 / scale percent (scale a power of 10), rounded half up, no floating point
    static inline uint64_t scaledPercent(uint64_t part, uint64_t total, uint64_t scale)
    {
        if (total == 0) return 0;
        while (total > UINT64_MAX / 10)
        {
            part >>= 1;
            total >>= 1;
        }
        uint64_t result = part / total;
        uint64_t rem = part % total;
        for (uint64_t digit = 1; digit < 100 * scale; digit *= 10)
        {
            rem *= 10;
            result = result * 10 + rem / total;
            rem %= total;
        }
        if (rem >= total - rem) result++;
        return result;
    }

    inline void generateProcessData()
    {
        klib::String outFile;

        for (ProcessStat& p : this->processStats)
        {
            uint64_t percent = Stats::scaledPercent(p.instr, this->totalInstructions, 100);
            outFile += klib::format("%d %s %llu.%02llu\n", p.pid, p.name.c_str(), static_cast<unsigned long long>(percent / 100), static_cast<unsigned long long>(percent % 100));
        }
        if (this->port != nullptr) this->port->write(DEBUG_CHANNEL_PROCESS_STATS, outFile);
    }
    klib::Vector<Stats::ProcessStat> processStats;
    // a static member: a function-local static would register its destructor through atexit (-fno-use-cxa-atexit)
    static Stats instance;
};

inline Stats Stats::instance;

#define STATS Stats::getInstance()
