#include "BlockDevice.hpp"
#include "BootInfo.hpp"
#include "CLINT.hpp"
#include "DebugPort.hpp"
#include "DiskImage.hpp"
#include "Machine.hpp"
#include "Memory.hpp"
#include "RTC.hpp"
#include "SysCon.hpp"
#include "UART.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <elf.h>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

// raw mode stops a machine that never powers off
static const uint64_t RAW_MAX_INSTRUCTIONS = 50000000;
// host stdin is polled every 64K instructions while a guest waits for input: one poll() syscall per interval
// costs well under 1% even then, and the latency stays below a millisecond at simulator speed (the quantum is 5000)
static const uint64_t UART_POLL_INTERVAL = 65536;

// packed by mkdisk at build time (path set by CMake)
#ifndef DISK_IMAGE_PATH
#define DISK_IMAGE_PATH "build/disk.img"
#endif

// the guest kernel, linked by scripts/compile_kernel.sh (path set by CMake)
#ifndef KERNEL_IMAGE_PATH
#define KERNEL_IMAGE_PATH "build/kernel.elf"
#endif

// the machine: RAM and devices on the bus
struct Board
{
    Memory memory;
    SysCon sysCon;
    Machine cpu;
    CLINT clint{&cpu};
    UART uart{&cpu};
    DebugPort debugPort;
    RTC rtc;
    std::unique_ptr<BlockDevice> disk;
};

static Board* board = nullptr;
static bool printLogs = false;
// the kernel booted: the summary gets the machine's instruction counts
static bool kernelBooted = false;
// -persist: the disk goes back to the image file at exit
static bool persistDisk = false;

static void buildBoard(std::vector<Byte> diskImage)
{
    board = new Board();
    board->disk.reset(new BlockDevice(&board->cpu.getBus(), std::move(diskImage)));
    board->cpu.attachCLINT(&board->clint);
    board->cpu.attachUART(&board->uart);

    // physical address map
    Bus& bus = board->cpu.getBus();
    bus.map(MEMORY_BASE, MEMORY_SIZE, &board->memory);
    bus.map(SYSCON_BASE, SYSCON_SIZE, &board->sysCon);
    bus.map(CLINT_BASE, CLINT_SIZE, &board->clint);
    bus.map(UART_BASE, UART_SIZE, &board->uart);
    bus.map(BLOCKDEV_BASE, BLOCKDEV_SIZE, board->disk.get());
    bus.map(DEBUGPORT_BASE, DEBUGPORT_SIZE, &board->debugPort);
    bus.map(RTC_BASE, RTC_SIZE, &board->rtc);
}

// counted by the hart, not the kernel: every retired instruction and the share retired in M-mode
static void printMachineSummary()
{
    uint64_t total = board->cpu.getInstret();
    uint64_t kernel = board->cpu.getMachineInstret();
    char line[128];
    std::snprintf(line, sizeof(line), "%-25s: %10llu\n", "Total Instructions", static_cast<unsigned long long>(total));
    std::cout << line;
    std::snprintf(line, sizeof(line), "%-25s: %10llu\n", "Kernel Instructions", static_cast<unsigned long long>(kernel));
    std::cout << line;
    // kernel / total with 2 decimals, rounded
    uint64_t share = (total == 0) ? 0 : (kernel * 10000 + total / 2) / total;
    std::snprintf(line, sizeof(line), " Kernel Share: %llu.%02llu%% (Kernel/Total)\n", static_cast<unsigned long long>(share / 100), static_cast<unsigned long long>(share % 100));
    std::cout << line;
    std::snprintf(line, sizeof(line), "%-25s: %10llu\n", "Page Table Walks", static_cast<unsigned long long>(board->cpu.getPageWalks()));
    std::cout << line;
    std::cout << "============================================\n";
}

// at exit, also when the kernel halts the machine: console output, logs (-logs only),
// the stats summary and a panic message, then process_stats.txt
static void flushBoard()
{
    if (board == nullptr) return;
    board->uart.flush();

    const DebugPort& port = board->debugPort;
    if (printLogs)
    {
        std::cout << "\nLogs:=======================================\n";
        std::cout << port.getChannel(DEBUG_CHANNEL_LOG);
    }
    std::cout << port.getChannel(DEBUG_CHANNEL_SUMMARY);
    if (kernelBooted && !port.getChannel(DEBUG_CHANNEL_SUMMARY).empty()) printMachineSummary();
    std::cout.flush();
    std::cerr << port.getChannel(DEBUG_CHANNEL_PANIC);

    if (persistDisk && board->disk)
    {
        const std::vector<Byte>& blocks = board->disk->getData();
        std::ofstream imageFile(DISK_IMAGE_PATH, std::ios::binary | std::ios::trunc);
        imageFile.write(reinterpret_cast<const char*>(blocks.data()), static_cast<std::streamsize>(blocks.size()));
        if (!imageFile) std::cerr << "Warning: cannot write the disk image back to " << DISK_IMAGE_PATH << std::endl;
    }

    if (!port.getChannel(DEBUG_CHANNEL_SUMMARY).empty())
    {
        std::ofstream outFile("process_stats.txt");
        outFile << port.getChannel(DEBUG_CHANNEL_PROCESS_STATS);
    }

    delete board;
    board = nullptr;
}

static std::vector<std::string> parseArgs(int argc, char* argv[])
{
    std::vector<std::string> args;
    for (int i = 0; i < argc; ++i) args.push_back(std::string(argv[i]));
    return args;
}

static bool parseEnableLogs(const std::vector<std::string>& args)
{
    for (const std::string& arg : args)
    {
        if (arg == "-logs")
            return true;
    }
    return false;
}

static bool parseEnablePersist(const std::vector<std::string>& args)
{
    for (const std::string& arg : args)
    {
        if (arg == "-persist")
            return true;
    }
    return false;
}

static std::vector<std::string> parseELFFiles(const std::vector<std::string>& args)
{
    std::vector<std::string> elfFiles;
    for (const std::string& arg : args)
    {
        if (arg.size() >= 4 && arg.substr(arg.size() - 4) == ".elf")
            elfFiles.push_back(arg);
    }
    return elfFiles;
}

// copies the PT_LOAD segments of a bare-metal ELF to their physical addresses, return the entry point or 0
static Addr loadRawELF(const std::string& filename, Bus& bus)
{
    std::ifstream file(filename, std::ios::binary);
    if (!file) return 0;

    Elf32_Ehdr ehdr;
    if (!file.read(reinterpret_cast<char*>(&ehdr), sizeof(ehdr))) return 0;
    if (ehdr.e_ident[EI_MAG0] != ELFMAG0 || ehdr.e_ident[EI_MAG1] != ELFMAG1 ||
        ehdr.e_ident[EI_MAG2] != ELFMAG2 || ehdr.e_ident[EI_MAG3] != ELFMAG3 ||
        ehdr.e_ident[EI_CLASS] != ELFCLASS32 || ehdr.e_machine != EM_RISCV)
        return 0;

    for (int i = 0; i < ehdr.e_phnum; ++i)
    {
        Elf32_Phdr phdr;
        file.seekg(ehdr.e_phoff + i * sizeof(Elf32_Phdr));
        if (!file.read(reinterpret_cast<char*>(&phdr), sizeof(phdr))) return 0;
        if (phdr.p_type != PT_LOAD) continue;

        std::vector<char> data(phdr.p_filesz);
        file.seekg(phdr.p_offset);
        if (!file.read(data.data(), phdr.p_filesz)) return 0;

        // file bytes, then zeroed bss
        for (Addr off = 0; off < phdr.p_memsz; ++off)
        {
            Word byte = (off < phdr.p_filesz) ? static_cast<Byte>(data[off]) : 0;
            if (!bus.store(phdr.p_paddr + off, 1, byte)) return 0;
        }
    }
    return ehdr.e_entry;
}

// steps the machine until it powers off or maxSteps instructions ran, polling host stdin now and then
static void runMachine(uint64_t maxSteps)
{
    Machine& cpu = board->cpu;
    SysCon& sysCon = board->sysCon;
    for (uint64_t steps = 1; steps <= maxSteps && !sysCon.isPoweredOff(); ++steps)
    {
        cpu.step();
        if ((steps & (UART_POLL_INTERVAL - 1)) == 0) board->uart.pollInput();
    }
}

// bare-metal run: no kernel, M-mode at the ELF entry, traps go to mtvec, the exit code comes from SysCon
static int runRaw(const std::string& filename)
{
    DiskImage image;
    buildBoard(image.getData());
    Machine& cpu = board->cpu;
    SysCon& sysCon = board->sysCon;

    Addr entry = loadRawELF(filename, cpu.getBus());
    if (entry == 0)
    {
        std::cout << "Loading raw ELF: " << filename << " failed." << std::endl;
        return 1;
    }
    cpu.setPC(entry);

    runMachine(RAW_MAX_INSTRUCTIONS);

    if (!sysCon.isPoweredOff())
    {
        std::cout << "Raw: no poweroff after " << RAW_MAX_INSTRUCTIONS << " instructions, pc 0x" << std::hex << cpu.getPC() << std::dec << std::endl;
        return 1;
    }
    return static_cast<int>(sysCon.getExitCode());
}

// BootInfo at the top of RAM: what the kernel should launch
static bool writeBootInfo(const std::vector<std::string>& filenames)
{
    BootInfo info;
    std::memset(&info, 0, sizeof(info));
    info.magic = BOOTINFO_MAGIC;
    info.ramBase = MEMORY_BASE;
    info.ramSize = MEMORY_SIZE;
    info.flags = printLogs ? BOOTINFO_FLAG_LOGS : 0;

    for (const std::string& filename : filenames)
    {
        // no room in BootInfo, same message as a failed load
        if (info.numPrograms == static_cast<uint32_t>(MAX_PROCESS) || filename.size() >= MAX_FILE_NAME_LENGTH)
        {
            std::cout << "Create Process with filename: " << filename << " failed." << std::endl;
            return false;
        }
        std::memcpy(info.names[info.numPrograms], filename.c_str(), filename.size());
        info.numPrograms++;
    }

    std::memcpy(board->memory.data() + (BOOTINFO_ADDR - MEMORY_BASE), &info, sizeof(info));
    return true;
}

// boots the guest kernel like firmware would: M-mode at its entry, a0 = hart id, a1 = &BootInfo,
// then runs until the kernel powers the machine off
static int runKernel()
{
    Machine& cpu = board->cpu;
    SysCon& sysCon = board->sysCon;

    Addr entry = loadRawELF(KERNEL_IMAGE_PATH, cpu.getBus());
    if (entry == 0)
    {
        std::cerr << "Loading the kernel " << KERNEL_IMAGE_PATH << " failed." << std::endl;
        return 1;
    }
    cpu.setPC(entry);
    cpu.writeReg(10, 0);
    cpu.writeReg(11, BOOTINFO_ADDR);
    kernelBooted = true;

    runMachine(UINT64_MAX);
    return static_cast<int>(sysCon.getExitCode());
}

int main(int argc, char* argv[])
{
    if (argc < 2)
    {
        std::cout << "Usage: ./rv32umos <elf_file 1> <elf_file 2> <elf_file 3> ... <-logs> <-persist>\n";
        std::cout << "       ./rv32umos -raw <bare-metal elf>\n";
        return 1;
    }

    // the devices print what they collected however the machine stops (poweroff, kernel panic, early return)
    std::atexit(flushBoard);

    if (std::string(argv[1]) == "-raw")
    {
        if (argc < 3) return 1;
        return runRaw(argv[2]);
    }

    std::vector<std::string> args = parseArgs(argc, argv);
    printLogs = parseEnableLogs(args);
    persistDisk = parseEnablePersist(args);
    std::vector<std::string> filenames = parseELFFiles(args);

    // the disk: the build's image, every program from the command line (re)written from the host file
    // so a rebuilt ELF replaces a stale copy (guest writes stay in memory unless -persist)
    DiskImage image;
    if (!image.load(DISK_IMAGE_PATH))
    {
        std::cerr << "Warning: no disk image at " << DISK_IMAGE_PATH << ", starting with an empty disk." << std::endl;
        image.format();
    }
    for (const std::string& filename : filenames)
    {
        // a missing host file keeps the image's copy
        if (!std::ifstream(filename)) continue;
        image.removeFile(filename);
        image.addHostFile(filename, filename);
    }
    buildBoard(std::move(image.getData()));
    if (!writeBootInfo(filenames)) return 1;

    return runKernel();
}
