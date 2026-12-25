#pragma once
#include "CSRAccess.hpp"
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

    inline void addInstructions(uint64_t count) { this->local().instructions += count; }
    inline void incContextSwitches() { this->local().contextSwitches++; }
    inline void incPageFaults() { this->local().pageFaults++; }
    inline void incSyscalls() { this->local().syscalls++; }
    inline void incDiskReads() { this->local().diskReads++; }
    inline void incDiskWrites() { this->local().diskWrites++; }
    inline void incAllocatedFrames() { this->local().allocatedFrames++; }
    inline void incSwapIns() { this->local().swapIns++; }
    inline void incSwapOuts() { this->local().swapOuts++; }

    // CPU usage per process
    inline void recordProcessStats(int pid, const klib::String& name, uint64_t instr)
    {
        if (this->processStats.size() < MAX_PROCESS_STATS) this->processStats.push_back({pid, name, instr});
    }

    inline void attach(DebugPortDriver* debugPort) { this->port = debugPort; }

    inline void printSummary()
    {
        klib::String out;
        out += "\n============================================\n";
        out += "            MACHINE STATISTICS              \n";
        out += "============================================\n";

        Counters total = this->sum();
        printMetric(out, "User Instructions", total.instructions);
        printMetric(out, "Total Syscalls", total.syscalls);
        printMetric(out, "Total Page Faults", total.pageFaults);
        printMetric(out, "Total Page Swap Ins", total.swapIns);
        printMetric(out, "Total Page Swap Outs", total.swapOuts);
        printMetric(out, "Context Switches", total.contextSwitches);
        printMetric(out, "Disk Reads (4KB)", total.diskReads);
        printMetric(out, "Disk Writes (4KB)", total.diskWrites);
        printMetric(out, "Physical Frames Used", total.allocatedFrames);

        out += "--------------------------------------------\n";

        // faults per 100 instructions with 4 decimals, in units of 1/10000 percent
        uint64_t pagingRate = Stats::scaledPercent(total.pageFaults, total.instructions, 10000);
        out += klib::format(" Paging Rate: %llu.%04llu%% (Faults/Instr)\n", static_cast<unsigned long long>(pagingRate / 10000), static_cast<unsigned long long>(pagingRate % 10000));

        out += "============================================\n";
        if (this->port != nullptr) this->port->write(DEBUG_CHANNEL_SUMMARY, out);
        this->generateProcessData();
    }

    inline void reset()
    {
        for (Counters& counters : this->harts) counters = Counters();
    }

private:
    Stats() = default;

    struct Counters
    {
        uint64_t instructions = 0;
        uint64_t contextSwitches = 0;
        uint64_t pageFaults = 0;
        uint64_t syscalls = 0;
        uint64_t diskReads = 0;
        uint64_t diskWrites = 0;
        uint64_t allocatedFrames = 0;
        uint64_t swapIns = 0;
        uint64_t swapOuts = 0;
    };

    // one set per hart: no two harts write the same counter
    Counters harts[MAX_HARTS];

    static constexpr size_t MAX_PROCESS_STATS = 64;

    inline Counters& local() { return this->harts[CSRAccess::read<CSR_MHARTID>()]; }

    inline Counters sum() const
    {
        Counters total;
        for (const Counters& c : this->harts)
        {
            total.instructions += c.instructions;
            total.contextSwitches += c.contextSwitches;
            total.pageFaults += c.pageFaults;
            total.syscalls += c.syscalls;
            total.diskReads += c.diskReads;
            total.diskWrites += c.diskWrites;
            total.allocatedFrames += c.allocatedFrames;
            total.swapIns += c.swapIns;
            total.swapOuts += c.swapOuts;
        }
        return total;
    }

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
        uint64_t total = this->sum().instructions;

        for (ProcessStat& p : this->processStats)
        {
            uint64_t percent = Stats::scaledPercent(p.instr, total, 100);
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
