#pragma once
#include "DebugPortDriver.hpp"
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

class Stats
{
private:
    struct ProcessStat
    {
        int pid;
        std::string name;
        std::size_t instr;
    };

public:
    static Stats& getInstance()
    {
        static Stats instance;
        return instance;
    }

    inline void incInstructions() { this->totalInstructions++; }
    inline void incContextSwitches() { this->totalContextSwitches++; }
    inline void incPageFaults() { this->totalPageFaults++; }
    inline void incTlbMisses() { this->totalTlbMisses++; }
    inline void incDirtyFaults() { this->totalDirtyFaults++; }
    inline void incSyscalls() { this->totalSyscalls++; }
    inline void incDiskReads() { this->totalDiskReads++; }
    inline void incDiskWrites() { this->totalDiskWrites++; }
    inline void incAllocatedFrames() { this->totalAllocatedFrames++; }
    inline void incSwapIns() { this->totalSwapIns++; }
    inline void incSwapOuts() { this->totalSwapOuts++; }

    // CPU usage per process
    inline void recordProcessStats(int pid, const std::string& name, std::size_t instr) { this->processStats.push_back({pid, name, instr}); }

    // the summary and the process_stats.txt contents go to their debug port channels
    inline void attach(DebugPortDriver* debugPort) { this->port = debugPort; }

    inline void printSummary()
    {
        std::ostringstream out;
        out << "\n============================================\n";
        out << "            MACHINE STATISTICS              \n";
        out << "============================================\n";

        printMetric(out, "Total Instructions", this->totalInstructions);
        printMetric(out, "Total Syscalls", this->totalSyscalls);
        printMetric(out, "Total Page Faults", this->totalPageFaults);
        printMetric(out, "TLB Misses", this->totalTlbMisses);
        printMetric(out, "Dirty Faults", this->totalDirtyFaults);
        printMetric(out, "Total Page Swap Ins", this->totalSwapIns);
        printMetric(out, "Total Page Swap Outs", this->totalSwapOuts);
        printMetric(out, "Context Switches", this->totalContextSwitches);
        printMetric(out, "Disk Reads (4KB)", this->totalDiskReads);
        printMetric(out, "Disk Writes (4KB)", this->totalDiskWrites);
        printMetric(out, "Physical Frames Used", this->totalAllocatedFrames);

        out << "--------------------------------------------\n";

        double pagingRate = (this->totalInstructions > 0) ? (double)this->totalPageFaults / this->totalInstructions * 100.0 : 0.0;

        out << " Paging Rate: " << std::fixed << std::setprecision(4)
            << pagingRate << "% (Faults/Instr)\n";

        out << "============================================\n";
        if (this->port != nullptr) this->port->write(DEBUG_CHANNEL_SUMMARY, out.str());
        this->generateProcessData();
    }

    inline void reset()
    {
        this->totalInstructions = 0;
        this->totalContextSwitches = 0;
        this->totalPageFaults = 0;
        this->totalTlbMisses = 0;
        this->totalDirtyFaults = 0;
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
    // refills of a resident page with no permission change
    uint64_t totalTlbMisses = 0;
    // first-write faults that set the dirty bit and re-install W
    uint64_t totalDirtyFaults = 0;
    uint64_t totalSyscalls = 0;
    uint64_t totalDiskReads = 0;
    uint64_t totalDiskWrites = 0;
    uint64_t totalAllocatedFrames = 0;
    uint64_t totalSwapIns = 0;
    uint64_t totalSwapOuts = 0;

    DebugPortDriver* port = nullptr;

    inline void printMetric(std::ostringstream& out, const std::string& label, uint64_t value)
    {
        out << std::left << std::setw(25) << label
                  << ": " << std::right << std::setw(10) << value << "\n";
    }

    inline void generateProcessData()
    {
        // one line per process: pid name cpu%
        std::ostringstream outFile;

        for (ProcessStat& p : this->processStats)
        {
            int pid = p.pid;
            std::string name = p.name;
            std::size_t instr = p.instr;

            double percent = (this->totalInstructions > 0) ? ((double)instr / this->totalInstructions) * 100.0 : 0.0;

            outFile << pid << " " << name << " " << std::fixed << std::setprecision(2) << percent << "\n";
        }
        if (this->port != nullptr) this->port->write(DEBUG_CHANNEL_PROCESS_STATS, outFile.str());
    }
    std::vector<Stats::ProcessStat> processStats;
};

#define STATS Stats::getInstance()