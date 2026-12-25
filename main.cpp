#include "BlockDevice.hpp"
#include "CLINT.hpp"
#include "Cluster.hpp"
#include "DebugPort.hpp"
#include "DeviceTree.hpp"
#include "Display.hpp"
#include "DiskImage.hpp"
#include "Framebuffer.hpp"
#include "Keyboard.hpp"
#include "Machine.hpp"
#include "MachineLog.hpp"
#include "Memory.hpp"
#include "PLIC.hpp"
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

static const uint64_t RAW_MAX_INSTRUCTIONS = 50000000;
// host stdin is polled every 64K instructions while a guest waits for input, the clock while its alarm is set
static const uint64_t UART_POLL_INTERVAL = 65536;
static const int DISPLAY_POLL_MS = 10;

#ifndef DISK_IMAGE_PATH
#define DISK_IMAGE_PATH "build/disk.img"
#endif

#ifndef KERNEL_IMAGE_PATH
#define KERNEL_IMAGE_PATH "build/kernel.elf"
#endif

struct Board
{
    Memory memory;
    SysCon sysCon;
    Cluster cluster;
    CLINT clint;
    PLIC plic;
    UART uart;
    DebugPort debugPort;
    RTC rtc;
    std::unique_ptr<BlockDevice> disk;
    Framebuffer framebuffer;
    Keyboard keyboard;

    Board(std::size_t numHarts, Addr ramSize) : memory(ramSize), cluster(numHarts), uart(&plic), rtc(&plic), framebuffer(&cluster.getBus()) {}
};

static Board* board = nullptr;
static bool printLogs = false;
static bool kernelBooted = false;
static bool persistDisk = false;
static std::string keysToType;
static std::string fbDumpPath;
static bool useGui = true;
static Display* display = nullptr;
static std::size_t numCores = 1;
static Addr ramSize = MEMORY_DEFAULT_SIZE;
static uint32_t shuffleSeed = 0;

static void buildBoard(std::vector<Byte> diskImage)
{
    HWLOG("MACHINE", "%zu hart(s), %u MB RAM at 0x%08x", numCores, ramSize / (1024 * 1024), MEMORY_BASE);
    board = new Board(numCores, ramSize);
    board->cluster.setRamSize(ramSize);
    board->cluster.setShuffle(shuffleSeed);
    board->disk.reset(new BlockDevice(&board->cluster.getBus(), &board->plic, &board->clint, std::move(diskImage)));
    for (std::size_t i = 0; i < numCores; ++i)
    {
        board->clint.attachHart(i, &board->cluster.hart(i));
        board->plic.attachHart(i, &board->cluster.hart(i));
    }
    board->cluster.attachCLINT(&board->clint);
    board->cluster.attachPLIC(&board->plic);
    board->cluster.attachUART(&board->uart);
    board->cluster.attachRTC(&board->rtc);

    Bus& bus = board->cluster.getBus();
    bus.map(MEMORY_BASE, ramSize, &board->memory);
    bus.map(SYSCON_BASE, SYSCON_SIZE, &board->sysCon);
    bus.map(CLINT_BASE, CLINT_SIZE, &board->clint);
    bus.map(PLIC_BASE, PLIC_SIZE, &board->plic);
    bus.map(UART_BASE, UART_SIZE, &board->uart);
    bus.map(BLOCKDEV_BASE, BLOCKDEV_SIZE, board->disk.get());
    bus.map(DEBUGPORT_BASE, DEBUGPORT_SIZE, &board->debugPort);
    bus.map(RTC_BASE, RTC_SIZE, &board->rtc);
    bus.map(FB_BASE, FB_SIZE, &board->framebuffer);
    bus.map(KBD_BASE, KBD_SIZE, &board->keyboard);
}

// counted by the hart, not by the kernel
static void printMachineSummary()
{
    uint64_t total = board->cluster.getInstret();
    uint64_t kernel = board->cluster.getMachineInstret();
    char line[128];
    std::snprintf(line, sizeof(line), "%-25s: %10llu\n", "Total Instructions", static_cast<unsigned long long>(total));
    std::cout << line;
    std::snprintf(line, sizeof(line), "%-25s: %10llu\n", "Kernel Instructions", static_cast<unsigned long long>(kernel));
    std::cout << line;
    uint64_t share = (total == 0) ? 0 : (kernel * 10000 + total / 2) / total;
    std::snprintf(line, sizeof(line), " Kernel Share: %llu.%02llu%% (Kernel/Total)\n", static_cast<unsigned long long>(share / 100), static_cast<unsigned long long>(share % 100));
    std::cout << line;
    std::snprintf(line, sizeof(line), "%-25s: %10llu\n", "Page Table Walks", static_cast<unsigned long long>(board->cluster.getPageWalks()));
    std::cout << line;
    if (board->cluster.getNumHarts() > 1)
    {
        for (std::size_t i = 0; i < board->cluster.getNumHarts(); ++i)
        {
            std::string label = "Hart " + std::to_string(i) + " Instructions";
            std::snprintf(line, sizeof(line), "%-25s: %10llu\n", label.c_str(), static_cast<unsigned long long>(board->cluster.hart(i).getInstret()));
            std::cout << line;
        }
    }
    std::cout << "============================================\n";
}

// binary PPM (P6) of VRAM, XRGB8888 words to RGB
static void dumpFramebuffer()
{
    const Framebuffer& fb = board->framebuffer;
    std::ofstream file(fbDumpPath, std::ios::binary | std::ios::trunc);
    file << "P6\n" << fb.width() << " " << fb.height() << "\n255\n";
    const std::vector<Byte>& vram = fb.pixels();
    for (std::size_t i = 0; i + 3 < vram.size(); i += 4)
    {
        const char rgb[3] = {static_cast<char>(vram[i + 2]), static_cast<char>(vram[i + 1]), static_cast<char>(vram[i])};
        file.write(rgb, 3);
    }
    if (!file) std::cerr << "Warning: cannot write the framebuffer to " << fbDumpPath << std::endl;
}

// at exit, also when the kernel halts the machine
static void flushBoard()
{
    if (board == nullptr) return;
    board->uart.flush();

    const DebugPort& port = board->debugPort;
    if (printLogs)
    {
        std::cout << "\nKernel Logs:=======================================\n";
        std::cout << port.getChannel(DEBUG_CHANNEL_LOG);
    }
    if (MachineLog::isEnabled())
    {
        std::cout << "\nMachine Logs:=======================================\n";
        std::cout << MachineLog::getText();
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

    if (!fbDumpPath.empty() && board->framebuffer.frames() > 0) dumpFramebuffer();

    if (!port.getChannel(DEBUG_CHANNEL_SUMMARY).empty())
    {
        std::ofstream outFile("process_stats.txt");
        outFile << port.getChannel(DEBUG_CHANNEL_PROCESS_STATS);
    }

    delete display;
    display = nullptr;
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

static bool parseEnableMachineLogs(const std::vector<std::string>& args)
{
    for (const std::string& arg : args)
    {
        if (arg == "-hwlogs")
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

static bool parseCores(const std::vector<std::string>& args)
{
    for (std::size_t i = 1; i < args.size(); ++i)
    {
        if (args[i] != "-cores") continue;
        char* end = nullptr;
        long value = (i + 1 < args.size()) ? std::strtol(args[i + 1].c_str(), &end, 10) : 0;
        if (i + 1 >= args.size() || *end != '\0' || args[i + 1].empty() || value < 1 || value > static_cast<long>(MAX_HARTS))
        {
            std::cerr << "Invalid -cores value, expected 1.." << MAX_HARTS << std::endl;
            return false;
        }
        numCores = static_cast<std::size_t>(value);
    }
    return true;
}

static bool parseRam(const std::vector<std::string>& args)
{
    const long minMB = MEMORY_SIZE / (1024 * 1024);
    const long maxMB = MEMORY_MAX_SIZE / (1024 * 1024);
    for (std::size_t i = 1; i < args.size(); ++i)
    {
        if (args[i] != "-ram") continue;
        char* end = nullptr;
        long value = (i + 1 < args.size()) ? std::strtol(args[i + 1].c_str(), &end, 10) : 0;
        if (i + 1 >= args.size() || *end != '\0' || args[i + 1].empty() || value < minMB || value > maxMB)
        {
            std::cerr << "Invalid -ram value, expected " << minMB << ".." << maxMB << std::endl;
            return false;
        }
        ramSize = static_cast<Addr>(value) * 1024 * 1024;
    }
    return true;
}

static bool parseShuffle(const std::vector<std::string>& args)
{
    for (std::size_t i = 1; i < args.size(); ++i)
    {
        if (args[i] != "-shuffle") continue;
        char* end = nullptr;
        long long value = (i + 1 < args.size()) ? std::strtoll(args[i + 1].c_str(), &end, 10) : 0;
        if (i + 1 >= args.size() || *end != '\0' || args[i + 1].empty() || value < 0 || value > static_cast<long long>(UINT32_MAX))
        {
            std::cerr << "Invalid -shuffle value, expected 0.." << UINT32_MAX << std::endl;
            return false;
        }
        shuffleSeed = static_cast<uint32_t>(value);
    }
    return true;
}

// the value after an option, empty when absent
static std::string parseOptionValue(const std::vector<std::string>& args, const std::string& option)
{
    for (std::size_t i = 1; i + 1 < args.size(); ++i)
    {
        if (args[i] == option) return args[i + 1];
    }
    return "";
}

// an entry is "path.elf arg1 arg2": the path is its first word
static std::string programPath(const std::string& entry)
{
    return entry.substr(0, entry.find(' '));
}

static std::vector<std::string> parseELFFiles(const std::vector<std::string>& args)
{
    std::vector<std::string> elfFiles;
    for (std::size_t i = 0; i < args.size(); ++i)
    {
        const std::string& arg = args[i];
        // the value of -dumpdtb is not a program
        if (arg == "-dumpdtb")
        {
            ++i;
            continue;
        }
        std::string path = programPath(arg);
        if (path.size() >= 4 && path.substr(path.size() - 4) == ".elf")
            elfFiles.push_back(arg);
    }
    return elfFiles;
}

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

        for (Addr off = 0; off < phdr.p_memsz; ++off)
        {
            Word byte = (off < phdr.p_filesz) ? static_cast<Byte>(data[off]) : 0;
            if (!bus.store(phdr.p_paddr + off, 1, byte)) return 0;
        }
    }
    return ehdr.e_entry;
}

static void runMachine(uint64_t maxSteps)
{
    Cluster& cluster = board->cluster;
    SysCon& sysCon = board->sysCon;
    // a guest that sleeps retires too few instructions to reach the poll below in time
    if (display != nullptr)
    {
        cluster.setSleepHook(DISPLAY_POLL_MS, [&sysCon]() {
            if (display->poll()) sysCon.store(0, 4, 0);
        });
    }
    for (uint64_t steps = 1; steps <= maxSteps && !sysCon.isPoweredOff(); ++steps)
    {
        cluster.step();
        if ((steps & (UART_POLL_INTERVAL - 1)) == 0)
        {
            board->uart.pollInput();
            board->rtc.poll();
            if (display != nullptr && display->poll()) sysCon.store(0, 4, 0);
        }
    }
}

// bare-metal run: no kernel, M-mode at the ELF entry, exit code from SysCon
static int runRaw(const std::string& filename)
{
    DiskImage image;
    buildBoard(image.getData());
    Machine& cpu = board->cluster.hart(0);
    SysCon& sysCon = board->sysCon;

    Addr entry = loadRawELF(filename, board->cluster.getBus());
    if (entry == 0)
    {
        std::cout << "Loading raw ELF: " << filename << " failed." << std::endl;
        return 1;
    }
    for (std::size_t i = 0; i < numCores; ++i) board->cluster.hart(i).setPC(entry);
    HWLOG("MACHINE", "loaded %s, entry 0x%08x", filename.c_str(), entry);

    runMachine(RAW_MAX_INSTRUCTIONS);

    if (!sysCon.isPoweredOff())
    {
        std::cout << "Raw: no poweroff after " << RAW_MAX_INSTRUCTIONS << " instructions, pc 0x" << std::hex << cpu.getPC() << std::dec << std::endl;
        return 1;
    }
    return static_cast<int>(sysCon.getExitCode());
}

// boots the kernel like firmware: M-mode at its entry, a0 = hart id, a1 = the device tree on every hart
static int runKernel(const std::vector<Byte>& deviceTree)
{
    SysCon& sysCon = board->sysCon;

    Addr entry = loadRawELF(KERNEL_IMAGE_PATH, board->cluster.getBus());
    if (entry == 0)
    {
        std::cerr << "Loading the kernel " << KERNEL_IMAGE_PATH << " failed." << std::endl;
        return 1;
    }
    const Addr treeAddr = deviceTreeAddr(ramSize, deviceTree.size());
    std::memcpy(board->memory.data() + (treeAddr - MEMORY_BASE), deviceTree.data(), deviceTree.size());
    for (std::size_t i = 0; i < numCores; ++i)
    {
        Machine& hart = board->cluster.hart(i);
        hart.setPC(entry);
        hart.writeReg(10, static_cast<Word>(i));
        hart.writeReg(11, treeAddr);
    }
    HWLOG("MACHINE", "loaded %s, entry 0x%08x, device tree at 0x%08x", KERNEL_IMAGE_PATH, entry, treeAddr);
    kernelBooted = true;

    runMachine(UINT64_MAX);
    return static_cast<int>(sysCon.getExitCode());
}

int main(int argc, char* argv[])
{
    if (argc < 2)
    {
        std::cout << "Usage: ./rv32os <elf_file 1> <elf_file 2> <elf_file 3> ... <-logs> <-hwlogs> <-persist> <-cores N> <-ram MB> <-shuffle SEED> <-keys STR> <-fbdump PATH> <-nogui> <-dumpdtb PATH>\n";
        std::cout << "       ./rv32os -raw <bare-metal elf> <-cores N> <-ram MB> <-shuffle SEED> <-hwlogs>\n";
        return 1;
    }

    // the devices print what they collected however the machine stops
    std::atexit(flushBoard);

    std::vector<std::string> args = parseArgs(argc, argv);
    if (!parseCores(args) || !parseRam(args) || !parseShuffle(args)) return 1;

    if (parseEnableMachineLogs(args)) MachineLog::enable();

    if (args[1] == "-raw")
    {
        if (argc < 3) return 1;
        return runRaw(args[2]);
    }

    printLogs = parseEnableLogs(args);
    persistDisk = parseEnablePersist(args);
    keysToType = parseOptionValue(args, "-keys");
    fbDumpPath = parseOptionValue(args, "-fbdump");
    for (const std::string& arg : args) useGui = useGui && arg != "-nogui";
    std::vector<std::string> filenames = parseELFFiles(args);
    if (const std::string* rejected = findRejectedProgram(filenames))
    {
        std::cout << "Create Process with filename: " << *rejected << " failed." << std::endl;
        return 1;
    }
    const std::vector<Byte> deviceTree = buildDeviceTree(ramSize, numCores, printLogs, filenames);

    // like QEMU: write the tree of this machine and do not boot it
    if (args.back() == "-dumpdtb")
    {
        std::cerr << "Invalid -dumpdtb value, expected a path" << std::endl;
        return 1;
    }
    const std::string dtbPath = parseOptionValue(args, "-dumpdtb");
    if (!dtbPath.empty())
    {
        std::ofstream file(dtbPath, std::ios::binary | std::ios::trunc);
        file.write(reinterpret_cast<const char*>(deviceTree.data()), static_cast<std::streamsize>(deviceTree.size()));
        file.close();
        if (!file) std::cerr << "Cannot write the device tree to " << dtbPath << std::endl;
        return file ? 0 : 1;
    }

    // every program on the command line is rewritten from the host file, so a rebuilt ELF replaces a stale copy
    DiskImage image;
    if (!image.load(DISK_IMAGE_PATH))
    {
        std::cerr << "Warning: no disk image at " << DISK_IMAGE_PATH << ", starting with an empty disk." << std::endl;
        image.format();
    }
    for (const std::string& entry : filenames)
    {
        std::string filename = programPath(entry);
        if (!std::ifstream(filename)) continue;
        image.removeFile(filename);
        image.addHostFile(filename, filename);
    }
    buildBoard(std::move(image.getData()));
    for (char c : keysToType)
    {
        board->keyboard.push(static_cast<Byte>(c), true);
        board->keyboard.push(static_cast<Byte>(c), false);
    }

    if (useGui)
    {
        display = new Display(&board->framebuffer, &board->keyboard);
        board->framebuffer.setPresentCallback([]()
        {
            if (display->present()) board->sysCon.store(0, 4, 0);
        });
    }

    return runKernel(deviceTree);
}
