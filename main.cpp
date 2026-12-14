#include "Logger.hpp"
#include "Machine.hpp"
#include "Memory.hpp"
#include "RV32UMOS.hpp"
#include "Stats.hpp"
#include "SysCon.hpp"
#include <elf.h>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

// raw mode stops a machine that never powers off
static const uint64_t RAW_MAX_INSTRUCTIONS = 50000000;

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

static std::vector<std::string> parseElfFiles(const std::vector<std::string>& args)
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
static Addr loadRawElf(const std::string& filename, Bus& bus)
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

// bare-metal run: no kernel, M-mode at the ELF entry, traps go to mtvec, the exit code comes from SysCon
static int runRaw(const std::string& filename)
{
    Memory memory;
    SysCon sysCon;
    Machine cpu;
    cpu.getBus().map(MEMORY_BASE, MEMORY_SIZE, &memory);
    cpu.getBus().map(SYSCON_BASE, SYSCON_SIZE, &sysCon);

    Addr entry = loadRawElf(filename, cpu.getBus());
    if (entry == 0)
    {
        std::cout << "Loading raw ELF: " << filename << " failed." << std::endl;
        return 1;
    }
    cpu.setPC(entry);

    for (uint64_t i = 0; i < RAW_MAX_INSTRUCTIONS && !sysCon.isPoweredOff(); ++i) cpu.step();

    if (!sysCon.isPoweredOff())
    {
        std::cout << "Raw: no poweroff after " << RAW_MAX_INSTRUCTIONS << " instructions, pc 0x" << std::hex << cpu.getPC() << std::dec << std::endl;
        return 1;
    }
    return static_cast<int>(sysCon.getExitCode());
}

int main(int argc, char* argv[])
{
    if (argc < 2)
    {
        std::cout << "Usage: ./rv32umos <elf_file 1> <elf_file 2> <elf_file 3> ... <-logs>\n";
        std::cout << "       ./rv32umos -raw <bare-metal elf>\n";
        return 1;
    }

    if (std::string(argv[1]) == "-raw")
    {
        if (argc < 3) return 1;
        return runRaw(argv[2]);
    }

    std::vector<std::string> args = parseArgs(argc, argv);
    bool printLogs = parseEnableLogs(args);
    std::vector<std::string> filenames = parseElfFiles(args);

    // logs are only collected with -logs
    Logger::getInstance().setEnabled(printLogs);
    RV32UMOS::init();

    for (const std::string& filename : filenames)
    {
        bool ok = RV32UMOS::loadApplication(filename);
        if (!ok)
        {
            std::cout << "Create Process with filename: " << filename << " failed." << std::endl;
            RV32UMOS::destroy();
            return 1;
        }
    }

    RV32UMOS::start();
    if (printLogs) SHOW_LOGS();
    STATS.printSummary();
    RV32UMOS::destroy();
    return 0;
}
