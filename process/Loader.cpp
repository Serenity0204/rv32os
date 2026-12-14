#include "Loader.hpp"
#include "ELFDefs.hpp"
#include "Format.hpp"
#include "KernelAlias.hpp"
#include "Logger.hpp"
#include "Mem.hpp"
#include "Segment.hpp"
#include "Vector.hpp"

// exactly size bytes at offset of the file
static bool readAt(FileHandleInterface* file, int offset, void* out, size_t size)
{
    klib::Vector<Byte> buffer;
    if (file->seekTo(offset, 0) != offset) return false;
    if (file->read(buffer, size) != static_cast<int>(size)) return false;
    klib::memCopy(out, buffer.data(), size);
    return true;
}

int Loader::loadELF(const klib::String& filename)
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

int Loader::loadFromFile(const klib::String& filename, FileHandleInterface*& file)
{
    // elf header
    ELF32Header ehdr;
    if (!readAt(file, 0, &ehdr, sizeof(ehdr))) return -1;

    // Verify Magic: 0x7F 'E' 'L' 'F'
    if (ehdr.e_ident[ELF_EI_MAG0] != ELF_MAG0 || ehdr.e_ident[ELF_EI_MAG1] != ELF_MAG1 ||
        ehdr.e_ident[ELF_EI_MAG2] != ELF_MAG2 || ehdr.e_ident[ELF_EI_MAG3] != ELF_MAG3)
    {
        LOG(LOADER, ERROR, "Not a valid ELF file: " + filename);
        return -1;
    }

    // only 32-bit little endian RISC-V executables
    if (ehdr.e_ident[ELF_EI_CLASS] != ELF_CLASS32 || ehdr.e_ident[ELF_EI_DATA] != ELF_DATA2LSB ||
        ehdr.e_machine != ELF_EM_RISCV || ehdr.e_phentsize != sizeof(ELF32ProgramHeader))
    {
        LOG(LOADER, ERROR, "Not a RV32 ELF file: " + filename);
        return -1;
    }

    // Parse Program Headers (Segments) before touching any process slot
    klib::Vector<Segment> segments;
    for (int i = 0; i < ehdr.e_phnum; ++i)
    {
        ELF32ProgramHeader phdr;
        int offset = static_cast<int>(ehdr.e_phoff + i * sizeof(ELF32ProgramHeader));
        if (!readAt(file, offset, &phdr, sizeof(phdr)))
        {
            LOG(LOADER, ERROR, "Failed to read program headers: " + filename);
            return -1;
        }
        // only care about LOAD segments
        if (phdr.p_type != ELF_PT_LOAD) continue;

        Segment seg;
        seg.vaddr = phdr.p_vaddr;
        seg.memSize = phdr.p_memsz;
        seg.fileSize = phdr.p_filesz;
        seg.fileOffset = phdr.p_offset;
        seg.flags = phdr.p_flags;
        segments.push_back(seg);
    }

    int newPID = -1;
    for (size_t i = 0; i < K_PROC_MANAGER->processList.size(); ++i)
    {
        Process* p = K_PROC_MANAGER->processList[i];
        // slot holds a non active process
        if (!p->isActive())
        {
            p->recycle(filename, file);
            file = nullptr;
            newPID = static_cast<int>(i);
            break;
        }
    }

    // full
    if (newPID == -1) return -1;

    // the old exit code of this slot is gone once it is recycled
    K_PROC_MANAGER->exitCodes.erase(newPID);

    Process* process = K_PROC_MANAGER->processList[newPID];
    for (const Segment& seg : segments)
    {
        process->getSegments().push_back(seg);

        LOG(LOADER, INFO, "Segment: " + klib::toHex(seg.vaddr) + " Size: " + klib::toString(seg.memSize) + " Flags: " + klib::toString(seg.flags));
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

    LOG(LOADER, INFO, "Created Process " + klib::toString(newPID) + ": " + filename);
    return newPID;
}
