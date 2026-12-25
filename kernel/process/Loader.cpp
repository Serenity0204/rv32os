#include "Loader.hpp"
#include "ELFDefs.hpp"
#include "Format.hpp"
#include "KernelAlias.hpp"
#include "Kernel.hpp"
#include "Logger.hpp"
#include "Segment.hpp"
#include "Vector.hpp"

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

FileHandleInterface* Loader::openImage(const klib::String& commandLine, klib::Vector<klib::String>& argv, Image& image)
{
    size_t i = 0;
    while (i < commandLine.size())
    {
        while (i < commandLine.size() && commandLine[i] == ' ') ++i;
        size_t start = i;
        while (i < commandLine.size() && commandLine[i] != ' ') ++i;
        if (i > start) argv.push_back(klib::String(commandLine.c_str() + start, i - start));
    }
    if (argv.empty()) return nullptr;

    FileHandleInterface* file = K_VFS->open(argv[0]);
    if (file == nullptr) return nullptr;
    if (!Loader::readImage(argv[0], file, image))
    {
        file->release();
        return nullptr;
    }
    return file;
}

bool Loader::readImage(const klib::String& filename, FileHandleInterface* file, Image& image)
{
    // elf header
    ELF32Header ehdr;
    if (file->readAt(0, &ehdr, sizeof(ehdr)) != static_cast<int>(sizeof(ehdr))) return false;

    // Verify Magic: 0x7F 'E' 'L' 'F'
    if (ehdr.e_ident[ELF_EI_MAG0] != ELF_MAG0 || ehdr.e_ident[ELF_EI_MAG1] != ELF_MAG1 ||
        ehdr.e_ident[ELF_EI_MAG2] != ELF_MAG2 || ehdr.e_ident[ELF_EI_MAG3] != ELF_MAG3)
    {
        LOG(LOADER, ERROR, "Not a valid ELF file: " + filename);
        return false;
    }

    if (ehdr.e_ident[ELF_EI_CLASS] != ELF_CLASS32 || ehdr.e_ident[ELF_EI_DATA] != ELF_DATA2LSB ||
        ehdr.e_machine != ELF_EM_RISCV || ehdr.e_phentsize != sizeof(ELF32ProgramHeader))
    {
        LOG(LOADER, ERROR, "Not a RV32 ELF file: " + filename);
        return false;
    }

    for (int i = 0; i < ehdr.e_phnum; ++i)
    {
        ELF32ProgramHeader phdr;
        size_t offset = ehdr.e_phoff + i * sizeof(ELF32ProgramHeader);
        if (file->readAt(offset, &phdr, sizeof(phdr)) != static_cast<int>(sizeof(phdr)))
        {
            LOG(LOADER, ERROR, "Failed to read program headers: " + filename);
            return false;
        }
        // only care about LOAD segments
        if (phdr.p_type != ELF_PT_LOAD) continue;

        // page 0 stays unmapped so that NULL faults
        if (phdr.p_memsz > 0 && phdr.p_vaddr < KERNEL_PAGE_SIZE)
        {
            LOG(LOADER, ERROR, "Segment in page 0: " + filename);
            return false;
        }

        Segment seg;
        seg.vaddr = phdr.p_vaddr;
        seg.memSize = phdr.p_memsz;
        seg.fileSize = phdr.p_filesz;
        seg.fileOffset = phdr.p_offset;
        seg.flags = phdr.p_flags;
        image.segments.push_back(seg);
    }

    image.entry = ehdr.e_entry;
    if (!isInExecutableSegment(image.segments, image.entry))
    {
        LOG(LOADER, ERROR, "Entry point not executable: " + filename);
        return false;
    }
    return true;
}

void Loader::installSegments(Process* process, const Image& image)
{
    process->getSegments() = image.segments;
    for (const Segment& seg : image.segments)
        LOG(LOADER, INFO, "Segment: " + klib::toHex(seg.vaddr) + " Size: " + klib::toString(seg.memSize) + " Flags: " + klib::toString(seg.flags));
}

int Loader::loadELF(const klib::String& commandLine, FileHandleInterface* in, FileHandleInterface* out)
{
    klib::Vector<klib::String> argv;
    Image image;
    FileHandleInterface* file = Loader::openImage(commandLine, argv, image);
    if (file == nullptr) return -1;
    int pid = Loader::startProcess(image, argv, file, in, out);
    if (file != nullptr) file->release();
    return pid;
}

int Loader::startProcess(const Image& image, const klib::Vector<klib::String>& argv, FileHandleInterface*& file, FileHandleInterface* in, FileHandleInterface* out)
{
    const klib::String& filename = argv[0];
    int newPID = K_PROC_MANAGER->claimSlot(0, filename);
    // full
    if (newPID == -1) return -1;

    Process* process = K_PROC_MANAGER->processList[newPID];
    process->recycle(file);
    file = nullptr;
    Loader::installSegments(process, image);

    Thread* mainThread = process->createThread(image.entry, 0, 0);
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

bool Loader::exec(const klib::String& commandLine)
{
    if (!K_PROC_MANAGER->isOnlyMainThread()) return false;
    klib::Vector<klib::String> argv;
    Image image;
    FileHandleInterface* file = Loader::openImage(commandLine, argv, image);
    if (file == nullptr) return false;

    Thread* self = K_PROC_MANAGER->getCurrentThread();
    Process* process = self->getProcess();
    // no way back: the old program goes
    process->replaceExecutable(file);
    process->renameAndDropThreads(argv[0]);
    {
        SpinGuard guard(ProcessManager::lock);
        process->resetSignalHandlers(true);
    }
    self->dropHandler();
    Loader::installSegments(process, image);

    TrapFrame& frame = self->getTrapFrame();
    Addr kernelSp = frame.kernelSp;
    frame = TrapFrame();
    frame.kernelSp = kernelSp;
    frame.pc = image.entry;
    frame.regs[2] = self->getStackTop();

    if (!Loader::setupArgs(self, argv))
    {
        LOG(LOADER, ERROR, "Argument setup failed " + argv[0]);
        K_PROC_MANAGER->endProcess(process, -1, ProcessEnd::Crash);
    }
    else LOG(PROCESS, INFO, "Process " + klib::toString(process->getPID()) + " executes " + argv[0]);
    return true;
}
