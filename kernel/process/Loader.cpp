#include "Loader.hpp"
#include "ELFDefs.hpp"
#include "Format.hpp"
#include "KernelAlias.hpp"
#include "Kernel.hpp"
#include "Logger.hpp"
#include "Mem.hpp"
#include "Segment.hpp"
#include "Vector.hpp"

static bool readAt(FileHandleInterface* file, int offset, void* out, size_t size)
{
    klib::Vector<Byte> buffer;
    if (file->seekTo(offset, 0) != offset) return false;
    if (file->read(buffer, size) != static_cast<int>(size)) return false;
    klib::memCopy(out, buffer.data(), size);
    return true;
}

bool Loader::setupArgs(Thread* thread, const klib::Vector<klib::String>& argv)
{
    size_t argc = argv.size();
    klib::Vector<Addr> pointers;
    Addr sp = thread->getTrapFrame().regs[2];
    for (size_t i = 0; i < argc; ++i)
    {
        size_t size = argv[i].size() + 1;
        sp -= static_cast<Addr>(size);
        if (!Kernel::storeThreadBytes(thread, sp, reinterpret_cast<const Byte*>(argv[i].c_str()), size)) return false;
        pointers.push_back(sp);
    }
    pointers.push_back(0);

    sp &= ~static_cast<Addr>(15);
    sp -= static_cast<Addr>(pointers.size() * sizeof(Word));
    sp &= ~static_cast<Addr>(15);
    for (size_t i = 0; i < pointers.size(); ++i)
    {
        if (!Kernel::storeThreadWord(thread, sp + static_cast<Addr>(i * sizeof(Word)), pointers[i])) return false;
    }

    TrapFrame& frame = thread->getTrapFrame();
    frame.regs[2] = sp;
    frame.regs[10] = static_cast<Word>(argc);
    frame.regs[11] = sp;
    return true;
}

int Loader::loadELF(const klib::String& commandLine, FileHandleInterface* in, FileHandleInterface* out)
{
    klib::Vector<klib::String> argv;
    size_t i = 0;
    while (i < commandLine.size())
    {
        while (i < commandLine.size() && commandLine[i] == ' ') ++i;
        size_t start = i;
        while (i < commandLine.size() && commandLine[i] != ' ') ++i;
        if (i > start) argv.push_back(klib::String(commandLine.c_str() + start, i - start));
    }
    if (argv.empty()) return -1;

    const klib::String& filename = argv[0];
    FileHandleInterface* file = K_VFS->open(filename);
    if (file == nullptr) return -1;
    int pid = Loader::loadFromFile(filename, argv, file, in, out);
    if (file != nullptr) file->release();
    return pid;
}

int Loader::loadFromFile(const klib::String& filename, const klib::Vector<klib::String>& argv, FileHandleInterface*& file, FileHandleInterface* in, FileHandleInterface* out)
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

    if (ehdr.e_ident[ELF_EI_CLASS] != ELF_CLASS32 || ehdr.e_ident[ELF_EI_DATA] != ELF_DATA2LSB ||
        ehdr.e_machine != ELF_EM_RISCV || ehdr.e_phentsize != sizeof(ELF32ProgramHeader))
    {
        LOG(LOADER, ERROR, "Not a RV32 ELF file: " + filename);
        return -1;
    }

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

        // page 0 stays unmapped so that NULL faults
        if (phdr.p_memsz > 0 && phdr.p_vaddr < KERNEL_PAGE_SIZE)
        {
            LOG(LOADER, ERROR, "Segment in page 0: " + filename);
            return -1;
        }

        Segment seg;
        seg.vaddr = phdr.p_vaddr;
        seg.memSize = phdr.p_memsz;
        seg.fileSize = phdr.p_filesz;
        seg.fileOffset = phdr.p_offset;
        seg.flags = phdr.p_flags;
        segments.push_back(seg);
    }

    int newPID = -1;
    {
        SpinGuard guard(ProcessManager::lock);
        for (size_t i = 0; i < K_PROC_MANAGER->processList.size(); ++i)
        {
            Process* p = K_PROC_MANAGER->processList[i];
            // slot holds a non active process
            if (!p->isActive())
            {
                // a join of the new process must not see the old code
                K_PROC_MANAGER->exitCodes.erase(static_cast<int>(i));
                p->claim(filename);
                newPID = static_cast<int>(i);
                break;
            }
        }
    }

    // full
    if (newPID == -1) return -1;

    Process* process = K_PROC_MANAGER->processList[newPID];
    process->recycle(file);
    file = nullptr;
    for (const Segment& seg : segments)
    {
        process->getSegments().push_back(seg);

        LOG(LOADER, INFO, "Segment: " + klib::toHex(seg.vaddr) + " Size: " + klib::toString(seg.memSize) + " Flags: " + klib::toString(seg.flags));
    }

    Thread* mainThread = process->createThread(ehdr.e_entry, 0, 0);
    if (mainThread == nullptr)
    {
        // create main thread fails, kill the process
        process->discard();
        LOG(LOADER, ERROR, "Create process failed " + filename);
        return -1;
    }
    if (!Loader::setupArgs(mainThread, argv))
    {
        // it never became READY, so it cannot end itself
        mainThread->setState(ThreadState::TERMINATED);
        mainThread->freeKernelStack();
        process->discard();
        LOG(LOADER, ERROR, "Argument setup failed " + filename);
        return -1;
    }
    if (in != nullptr) process->shareFileHandle(FileDescriptor::STDIN, in);
    if (out != nullptr) process->shareFileHandle(FileDescriptor::STDOUT, out);
    {
        SpinGuard guard(Scheduler::lock);
        K_SCHEDULER->makeReady(mainThread);
    }

    LOG(LOADER, INFO, "Created Process " + klib::toString(newPID) + ": " + filename);
    return newPID;
}
