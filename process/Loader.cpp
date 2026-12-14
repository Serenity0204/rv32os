#include "Loader.hpp"
#include "KernelAlias.hpp"
#include "Logger.hpp"
#include "Segment.hpp"
#include "Utils.hpp"
#include <cstring>
#include <elf.h>
#include <vector>

// exactly size bytes at offset of the file
static bool readAt(FileHandleInterface* file, int offset, void* out, std::size_t size)
{
    std::vector<Byte> buffer;
    if (file->seekTo(offset, 0) != offset) return false;
    if (file->read(buffer, size) != static_cast<int>(size)) return false;
    std::memcpy(out, buffer.data(), size);
    return true;
}

int Loader::loadELF(const std::string& filename)
{
    // the executable comes from the filesystem, the process keeps it open for lazy loading
    FileHandleInterface* file = K_VFS->open(filename);
    if (file == nullptr) return -1;
    int pid = Loader::loadFromFile(filename, file);
    if (file != nullptr)
    {
        file->close();
        delete file;
    }
    return pid;
}

int Loader::loadFromFile(const std::string& filename, FileHandleInterface*& file)
{
    // elf header
    Elf32_Ehdr ehdr;
    if (!readAt(file, 0, &ehdr, sizeof(ehdr))) return -1;

    // Verify Magic: 0x7F 'E' 'L' 'F'
    if (ehdr.e_ident[EI_MAG0] != ELFMAG0 || ehdr.e_ident[EI_MAG1] != ELFMAG1 ||
        ehdr.e_ident[EI_MAG2] != ELFMAG2 || ehdr.e_ident[EI_MAG3] != ELFMAG3)
    {
        LOG(LOADER, ERROR, "Not a valid ELF file: " + filename);
        return -1;
    }

    // only 32-bit little endian RISC-V executables
    if (ehdr.e_ident[EI_CLASS] != ELFCLASS32 || ehdr.e_ident[EI_DATA] != ELFDATA2LSB ||
        ehdr.e_machine != EM_RISCV || ehdr.e_phentsize != sizeof(Elf32_Phdr))
    {
        LOG(LOADER, ERROR, "Not a RV32 ELF file: " + filename);
        return -1;
    }

    // Parse Program Headers (Segments) before touching any process slot
    std::vector<Segment> segments;
    for (int i = 0; i < ehdr.e_phnum; ++i)
    {
        Elf32_Phdr phdr;
        int offset = static_cast<int>(ehdr.e_phoff + i * sizeof(Elf32_Phdr));
        if (!readAt(file, offset, &phdr, sizeof(phdr)))
        {
            LOG(LOADER, ERROR, "Failed to read program headers: " + filename);
            return -1;
        }
        // only care about LOAD segments
        if (phdr.p_type != PT_LOAD) continue;

        Segment seg;
        seg.vaddr = phdr.p_vaddr;
        seg.memSize = phdr.p_memsz;
        seg.fileSize = phdr.p_filesz;
        seg.fileOffset = phdr.p_offset;
        seg.flags = phdr.p_flags;
        segments.push_back(seg);
    }

    int newPid = -1;
    for (size_t i = 0; i < K_PROC_MANAGER->processList.size(); ++i)
    {
        Process* p = K_PROC_MANAGER->processList[i];
        // slot holds a non active process
        if (!p->isActive())
        {
            p->recycle(filename, file);
            file = nullptr;
            newPid = static_cast<int>(i);
            break;
        }
    }

    // full
    if (newPid == -1) return -1;

    // the old exit code of this slot is gone once it is recycled
    K_PROC_MANAGER->exitCodes.erase(newPid);

    Process* process = K_PROC_MANAGER->processList[newPid];
    for (const Segment& seg : segments)
    {
        process->getSegments().push_back(seg);

        LOG(LOADER, INFO, "Segment: " + Utils::toHex(seg.vaddr) + " Size: " + std::to_string(seg.memSize) + " Flags: " + std::to_string(seg.flags));
    }

    Thread* mainThread = process->createThread(ehdr.e_entry, 0);
    if (mainThread == nullptr)
    {
        // create main thread fails, kill the process
        process->setActive(false);
        LOG(LOADER, ERROR, "Create process failed " + filename);
        return -1;
    }
    mainThread->setState(ThreadState::READY);

    K_PROC_MANAGER->activeThreads.push_back(mainThread);

    LOG(LOADER, INFO, "Created Process " + std::to_string(newPid) + ": " + filename);
    return newPid;
}
