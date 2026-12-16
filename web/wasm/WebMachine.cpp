#include "BlockDevice.hpp"
#include "BootInfo.hpp"
#include "CLINT.hpp"
#include "Cluster.hpp"
#include "DebugPort.hpp"
#include "DiskImage.hpp"
#include "HostIO.hpp"
#include "Machine.hpp"
#include "Memory.hpp"
#include "RTC.hpp"
#include "SysCon.hpp"
#include "UART.hpp"
#include <cstdio>
#include <cstring>
#include <elf.h>
#include <emscripten.h>
#include <exception>
#include <memory>
#include <string>
#include <vector>

enum RunStatus
{
    RUN_RUNNING = 0,
    RUN_WAITING_INPUT = 1,
    RUN_POWERED_OFF = 2,
    RUN_ERROR = 3
};

static const uint64_t UART_POLL_INTERVAL = 65536;

// mirrors main.cpp Board
struct Board
{
    Memory memory;
    SysCon sysCon;
    Cluster cluster{1};
    CLINT clint;
    // no PLIC: external interrupts go to hart 0 only
    UART uart{&cluster.hart(0)};
    DebugPort debugPort;
    RTC rtc;
    std::unique_ptr<BlockDevice> disk;
};

static Board* board = nullptr;
static std::vector<Byte> diskBytes;
static bool printLogs = false;
static bool kernelBooted = false;
static bool failed = false;
static uint64_t steps = 0;
static std::string lastError;
static std::string scratch;
static std::string report;

// mirrors main.cpp buildBoard
static void buildBoard(std::vector<Byte> diskImage)
{
    board = new Board();
    board->disk.reset(new BlockDevice(&board->cluster.getBus(), std::move(diskImage)));
    board->clint.attachHart(0, &board->cluster.hart(0));
    board->cluster.attachCLINT(&board->clint);
    board->cluster.attachUART(&board->uart);

    Bus& bus = board->cluster.getBus();
    bus.map(MEMORY_BASE, MEMORY_SIZE, &board->memory);
    bus.map(SYSCON_BASE, SYSCON_SIZE, &board->sysCon);
    bus.map(CLINT_BASE, CLINT_SIZE, &board->clint);
    bus.map(UART_BASE, UART_SIZE, &board->uart);
    bus.map(BLOCKDEV_BASE, BLOCKDEV_SIZE, board->disk.get());
    bus.map(DEBUGPORT_BASE, DEBUGPORT_SIZE, &board->debugPort);
    bus.map(RTC_BASE, RTC_SIZE, &board->rtc);
}

// mirrors main.cpp loadRawELF, reading from memory instead of a file
static Addr loadRawELF(const uint8_t* image, size_t size, Bus& bus)
{
    Elf32_Ehdr ehdr;
    if (size < sizeof(ehdr)) return 0;
    std::memcpy(&ehdr, image, sizeof(ehdr));
    if (ehdr.e_ident[EI_MAG0] != ELFMAG0 || ehdr.e_ident[EI_MAG1] != ELFMAG1 ||
        ehdr.e_ident[EI_MAG2] != ELFMAG2 || ehdr.e_ident[EI_MAG3] != ELFMAG3 ||
        ehdr.e_ident[EI_CLASS] != ELFCLASS32 || ehdr.e_machine != EM_RISCV)
        return 0;

    for (int i = 0; i < ehdr.e_phnum; ++i)
    {
        Elf32_Phdr phdr;
        uint64_t phOff = static_cast<uint64_t>(ehdr.e_phoff) + i * sizeof(Elf32_Phdr);
        if (phOff + sizeof(phdr) > size) return 0;
        std::memcpy(&phdr, image + phOff, sizeof(phdr));
        if (phdr.p_type != PT_LOAD) continue;
        if (static_cast<uint64_t>(phdr.p_offset) + phdr.p_filesz > size) return 0;

        for (Addr off = 0; off < phdr.p_memsz; ++off)
        {
            Word byte = (off < phdr.p_filesz) ? image[phdr.p_offset + off] : 0;
            if (!bus.store(phdr.p_paddr + off, 1, byte)) return 0;
        }
    }
    return ehdr.e_entry;
}

// mirrors main.cpp writeBootInfo
static bool writeBootInfo(const std::vector<std::string>& filenames)
{
    BootInfo info;
    std::memset(&info, 0, sizeof(info));
    info.magic = BOOTINFO_MAGIC;
    info.ramBase = MEMORY_BASE;
    info.ramSize = MEMORY_SIZE;
    info.flags = printLogs ? BOOTINFO_FLAG_LOGS : 0;
    info.numHarts = 1;

    for (const std::string& filename : filenames)
    {
        if (info.numPrograms == BOOTINFO_MAX_PROGRAMS || filename.size() >= MAX_FILE_NAME_LENGTH)
        {
            lastError = "Create Process with filename: " + filename + " failed.";
            return false;
        }
        std::memcpy(info.names[info.numPrograms], filename.c_str(), filename.size());
        info.numPrograms++;
    }

    std::memcpy(board->memory.data() + (BOOTINFO_ADDR - MEMORY_BASE), &info, sizeof(info));
    return true;
}

static void dropBoard()
{
    delete board;
    board = nullptr;
}

// mirrors main.cpp printMachineSummary, into a string
static std::string machineSummary()
{
    std::string text;
    if (board == nullptr) return text;
    uint64_t total = board->cluster.getInstret();
    uint64_t kernel = board->cluster.getMachineInstret();
    char line[128];
    std::snprintf(line, sizeof(line), "%-25s: %10llu\n", "Total Instructions", static_cast<unsigned long long>(total));
    text += line;
    std::snprintf(line, sizeof(line), "%-25s: %10llu\n", "Kernel Instructions", static_cast<unsigned long long>(kernel));
    text += line;
    uint64_t share = (total == 0) ? 0 : (kernel * 10000 + total / 2) / total;
    std::snprintf(line, sizeof(line), " Kernel Share: %llu.%02llu%% (Kernel/Total)\n", static_cast<unsigned long long>(share / 100), static_cast<unsigned long long>(share % 100));
    text += line;
    std::snprintf(line, sizeof(line), "%-25s: %10llu\n", "Page Table Walks", static_cast<unsigned long long>(board->cluster.getPageWalks()));
    text += line;
    text += "============================================\n";
    return text;
}

extern "C"
{

EMSCRIPTEN_KEEPALIVE void web_reset()
{
    dropBoard();
    HostIO::reset();
    kernelBooted = false;
    printLogs = false;
    failed = false;
    steps = 0;
    lastError.clear();
}

EMSCRIPTEN_KEEPALIVE void web_load_disk(const uint8_t* data, uint32_t len)
{
    diskBytes.assign(data, data + len);
}

// mirrors main.cpp main + runKernel setup; 0 = booted
EMSCRIPTEN_KEEPALIVE int web_boot(const uint8_t* kernel, uint32_t kernelLen, const char* names, int logs)
{
    web_reset();
    printLogs = logs != 0;

    std::vector<std::string> filenames;
    std::string list = names ? names : "";
    size_t start = 0;
    while (start < list.size())
    {
        size_t end = list.find('\n', start);
        if (end == std::string::npos) end = list.size();
        if (end > start) filenames.push_back(list.substr(start, end - start));
        start = end + 1;
    }

    if (diskBytes.empty())
    {
        DiskImage image;
        diskBytes = image.getData();
    }
    buildBoard(diskBytes);
    if (!writeBootInfo(filenames))
    {
        dropBoard();
        return 1;
    }

    Addr entry = loadRawELF(kernel, kernelLen, board->cluster.getBus());
    if (entry == 0)
    {
        lastError = "Loading the kernel failed.";
        dropBoard();
        return 2;
    }
    board->cluster.hart(0).setPC(entry);
    board->cluster.hart(0).writeReg(10, 0);
    board->cluster.hart(0).writeReg(11, BOOTINFO_ADDR);
    kernelBooted = true;
    return 0;
}

// mirrors main.cpp runMachine, sliced; the step counter survives across calls
EMSCRIPTEN_KEEPALIVE int web_run(uint32_t budget)
{
    if (board == nullptr || failed) return RUN_ERROR;
    Cluster& cluster = board->cluster;
    SysCon& sysCon = board->sysCon;
    int status = RUN_RUNNING;
    try
    {
        for (uint32_t done = 0; done < budget && !sysCon.isPoweredOff(); ++done)
        {
            ++steps;
            cluster.step();
            if ((steps & (UART_POLL_INTERVAL - 1)) == 0) board->uart.pollInput();
        }
        if (sysCon.isPoweredOff()) status = RUN_POWERED_OFF;
    }
    catch (const HostIO::WouldBlock&)
    {
        // the aborted step did not retire
        --steps;
        status = RUN_WAITING_INPUT;
    }
    catch (const std::exception& e)
    {
        failed = true;
        lastError = e.what();
        status = RUN_ERROR;
    }
    board->uart.flush();
    return status;
}

EMSCRIPTEN_KEEPALIVE void web_push_input(const uint8_t* data, uint32_t len)
{
    HostIO::pushInput(data, len);
}

EMSCRIPTEN_KEEPALIVE void web_input_eof()
{
    HostIO::closeInput();
}

EMSCRIPTEN_KEEPALIVE const char* web_output_ptr()
{
    return HostIO::output().data();
}

EMSCRIPTEN_KEEPALIVE uint32_t web_output_len()
{
    return static_cast<uint32_t>(HostIO::output().size());
}

EMSCRIPTEN_KEEPALIVE void web_output_clear()
{
    HostIO::output().clear();
}

EMSCRIPTEN_KEEPALIVE const char* web_channel_ptr(int channel)
{
    if (board == nullptr || channel < 0 || channel >= static_cast<int>(DEBUG_NUM_CHANNELS)) return nullptr;
    return board->debugPort.getChannel(static_cast<Word>(channel)).data();
}

EMSCRIPTEN_KEEPALIVE uint32_t web_channel_len(int channel)
{
    if (board == nullptr || channel < 0 || channel >= static_cast<int>(DEBUG_NUM_CHANNELS)) return 0;
    return static_cast<uint32_t>(board->debugPort.getChannel(static_cast<Word>(channel)).size());
}

// text of main.cpp printMachineSummary; the pointer is valid until the next call
EMSCRIPTEN_KEEPALIVE const char* web_machine_summary()
{
    scratch = machineSummary();
    return scratch.c_str();
}

// what native prints after the UART output at exit (flushBoard), stdout then stderr
EMSCRIPTEN_KEEPALIVE const char* web_exit_report_ptr()
{
    report.clear();
    if (board == nullptr) return report.data();
    board->uart.flush();
    const DebugPort& port = board->debugPort;
    if (printLogs)
    {
        report += "\nLogs:=======================================\n";
        report += port.getChannel(DEBUG_CHANNEL_LOG);
    }
    report += port.getChannel(DEBUG_CHANNEL_SUMMARY);
    if (kernelBooted && !port.getChannel(DEBUG_CHANNEL_SUMMARY).empty()) report += machineSummary();
    report += port.getChannel(DEBUG_CHANNEL_PANIC);
    return report.data();
}

EMSCRIPTEN_KEEPALIVE uint32_t web_exit_report_len()
{
    return static_cast<uint32_t>(report.size());
}

EMSCRIPTEN_KEEPALIVE double web_instret()
{
    return board ? static_cast<double>(board->cluster.getInstret()) : 0;
}

EMSCRIPTEN_KEEPALIVE double web_kernel_instret()
{
    return board ? static_cast<double>(board->cluster.getMachineInstret()) : 0;
}

EMSCRIPTEN_KEEPALIVE int web_exit_code()
{
    return board ? static_cast<int>(board->sysCon.getExitCode()) : 0;
}

EMSCRIPTEN_KEEPALIVE const char* web_last_error()
{
    return lastError.c_str();
}

}
