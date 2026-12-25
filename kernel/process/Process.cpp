#include "Process.hpp"
#include "CSRAccess.hpp"
#include "Format.hpp"
#include "KernelAlias.hpp"
#include "KernelHeap.hpp"
#include "Logger.hpp"
#include "SharedMemory.hpp"

Spinlock Process::releaseLock(LOCK_RANK_LEAF);
Word Process::releases = 0;
WaitQueue Process::spaceReleased;

Process::Process(int id, klib::String name)
{
    this->pcb = new PCB(id, name);
}

Process::~Process()
{
    if (this->pcb != nullptr)
    {
        delete this->pcb;
        this->pcb = nullptr;
    }
}

Thread* Process::createThread(Addr entryPC, Word arg0, Word arg1)
{
    if (!this->isExecutable(entryPC)) return nullptr;

    SpinGuard guard(ProcessManager::lock);
    int slot = this->findFreeThreadSlot();
    if (slot == -1) return nullptr;

    // not new: a full heap fails the call instead of the kernel
    void* kernelStack = KernelHeap::allocate(THREAD_KERNEL_STACK_SIZE);
    if (kernelStack == nullptr) return nullptr;

    Thread* thread = new Thread(slot, this, entryPC, Process::getSlotStackTop(slot), kernelStack);
    thread->getTrapFrame().regs[10] = arg0; // a0
    thread->getTrapFrame().regs[11] = arg1; // a1

    if (static_cast<size_t>(slot) == this->pcb->threads.size())
    {
        this->pcb->threads.push_back(thread);
        return thread;
    }

    {
        // the old thread of the slot may still be leaving its kernel stack
        SpinGuard schedulerGuard(Scheduler::lock);
        delete this->pcb->threads[slot];
    }
    this->pcb->threads[slot] = thread;
    return thread;
}

void Process::unlockSpace()
{
    this->pcb->spaceLock.release();
    // eviction waits here when every frame belongs to a locked address space
    Process::wakeSpaceWaiters();
}

Word Process::spaceReleases()
{
    SpinGuard guard(Process::releaseLock);
    return Process::releases;
}

void Process::waitForSpaceRelease(Word seen)
{
    SpinGuard guard(Process::releaseLock);
    if (Process::releases == seen) Process::spaceReleased.sleepUninterruptible(Process::releaseLock);
}

void Process::wakeSpaceWaiters()
{
    SpinGuard guard(Process::releaseLock);
    Process::releases++;
    Process::spaceReleased.wakeAll(0);
}

int Process::findFreeThreadSlot()
{
    klib::Vector<Thread*>& threads = this->pcb->threads;

    for (size_t i = 0; i < threads.size(); ++i)
    {
        if (threads[i]->getState() == ThreadState::TERMINATED && threads[i]->getHasBeenJoined())
            return static_cast<int>(i);
    }

    if (threads.size() < static_cast<size_t>(MAX_THREADS)) return static_cast<int>(threads.size());

    for (size_t i = 0; i < threads.size(); ++i)
    {
        if (threads[i]->getState() == ThreadState::TERMINATED) return static_cast<int>(i);
    }
    return -1;
}

Addr Process::getSlotStackTop(int slot)
{
    // slot 0 is the main thread, the others sit below it, each followed by a guard page
    if (slot == 0) return STACK_TOP;
    Addr mainBottom = STACK_TOP - MAIN_STACK_SIZE - GUARD_PAGE_SIZE;
    return mainBottom - static_cast<Addr>(slot - 1) * (THREAD_STACK_SIZE + GUARD_PAGE_SIZE);
}

int Process::addFileHandle(FileHandleInterface* handle)
{
    if (handle == nullptr) return -1;

    SpinGuard guard(ProcessManager::lock);
    // find the first ever fd slot
    int fd = -1;
    for (size_t i = 0; i < this->pcb->fdTable.size(); ++i)
    {
        if (this->pcb->fdTable[i] == nullptr)
        {
            fd = static_cast<int>(i);
            break;
        }
    }

    // no space
    if (fd == -1) return -1;
    this->pcb->fdTable[fd] = handle;
    return fd;
}

FileHandleInterface* Process::getFileHandle(int fd)
{
    if (fd < 0 || fd >= static_cast<int>(this->pcb->fdTable.size())) return nullptr;
    // looked up and retained in one step, another thread may close the fd
    SpinGuard guard(ProcessManager::lock);
    FileHandleInterface* handle = this->pcb->fdTable[fd];
    if (handle != nullptr) handle->retain();
    return handle;
}

bool Process::closeFileHandle(int fd)
{
    if (fd < 0 || fd >= static_cast<int>(this->pcb->fdTable.size())) return false;
    ProcessManager::lock.acquire();
    FileHandleInterface* h = this->pcb->fdTable[fd];
    this->pcb->fdTable[fd] = nullptr;
    ProcessManager::lock.release();
    if (h == nullptr) return false;
    // may sleep or wake
    h->release();
    return true;
}

void Process::shareFileHandle(int fd, FileHandleInterface* handle)
{
    ProcessManager::lock.acquire();
    FileHandleInterface* old = this->replaceFileHandle(fd, handle);
    ProcessManager::lock.release();
    // may sleep or wake
    if (old != nullptr) old->release();
}

bool Process::duplicateFileHandle(int oldFd, int newFd)
{
    int size = static_cast<int>(this->pcb->fdTable.size());
    if (oldFd < 0 || oldFd >= size || newFd < 0 || newFd >= size) return false;
    // one step: another thread may close or replace either fd
    ProcessManager::lock.acquire();
    FileHandleInterface* handle = this->pcb->fdTable[oldFd];
    FileHandleInterface* old = handle == nullptr ? nullptr : this->replaceFileHandle(newFd, handle);
    ProcessManager::lock.release();
    if (old != nullptr) old->release();
    return handle != nullptr;
}

FileHandleInterface* Process::replaceFileHandle(int fd, FileHandleInterface* handle)
{
    // before the old one is given back: they may be the same
    handle->retain();
    FileHandleInterface* old = this->pcb->fdTable[fd];
    this->pcb->fdTable[fd] = handle;
    return old;
}

Addr Process::sbrk(int increment)
{
    this->lockSpace();
    Addr oldBreak = this->pcb->programBreak;
    Addr newBreak = this->pcb->programBreak + increment;

    if (newBreak < HEAP_START || newBreak > HEAP_MAX_LIMIT)
    {
        this->unlockSpace();
        return 0;
    }
    this->pcb->programBreak = newBreak;

    // give back the whole pages between the new and the old break (none when growing)
    this->freePages((newBreak + KERNEL_PAGE_SIZE - 1) / KERNEL_PAGE_SIZE, (oldBreak + KERNEL_PAGE_SIZE - 1) / KERNEL_PAGE_SIZE);
    this->unlockSpace();
    return oldBreak;
}

void Process::freePages(Addr first, Addr end)
{
    for (Addr vpn = first; vpn < end; ++vpn)
    {
        auto it = this->pcb->pageTable->find(vpn);
        if (it == this->pcb->pageTable->end()) continue;
        K_VMM->unmapPage(this, vpn, it->second);
        if (it->second.valid || it->second.swapped) this->removePage();
        this->freePage(it->second);
        this->pcb->pageTable->erase(it);
    }
}

Addr Process::mmap(Word length, Word prot, Word flags, int fd, int offset)
{
    const Word knownFlags = MAP_SHARED | MAP_PRIVATE | MAP_FIXED | MAP_ANONYMOUS;
    if (length == 0 || length > MMAP_SIZE || (prot & ~(PROT_READ | PROT_WRITE | PROT_EXEC))) return MAP_FAILED;
    if ((flags & ~knownFlags) || !(flags & MAP_PRIVATE) || (flags & (MAP_SHARED | MAP_FIXED))) return MAP_FAILED;

    FileHandleInterface* file = nullptr;
    if (!(flags & MAP_ANONYMOUS))
    {
        if (offset < 0 || offset % KERNEL_PAGE_SIZE != 0) return MAP_FAILED;
        // the reference becomes the area's
        file = this->getFileHandle(fd);
        if (file == nullptr) return MAP_FAILED;
        if (file->type() != FileHandleInterface::Type::DiskFile)
        {
            file->release();
            return MAP_FAILED;
        }
    }
    Addr size = (length + KERNEL_PAGE_SIZE - 1) & ~(KERNEL_PAGE_SIZE - 1);

    this->lockSpace();
    // the lowest free range: move past whatever is in the way until nothing is
    Addr start = MMAP_BASE;
    bool moved = true;
    while (moved)
    {
        moved = false;
        for (const MappedArea& area : this->pcb->areas)
        {
            if (area.start >= start + size || area.end <= start) continue;
            start = area.end;
            moved = true;
        }
    }
    bool room = this->pcb->areas.size() < MMAP_MAX_AREAS && start + size <= VIRTUAL_MEMORY_SIZE;
    if (room) this->pcb->areas.push_back({start, start + size, prot, file, file == nullptr ? 0 : static_cast<size_t>(offset)});
    this->unlockSpace();

    if (room)
    {
        LOG(VMM, INFO, "PID " + klib::toString(this->getPID()) + " mmap " + klib::toHex(start) + ", " + klib::toString(size) + " bytes" + (file == nullptr ? " (anonymous)" : " (file)"));
        return start;
    }
    if (file != nullptr) file->release();
    return MAP_FAILED;
}

bool Process::munmap(Addr addr, Word length)
{
    if (addr % KERNEL_PAGE_SIZE != 0 || addr < MMAP_BASE || addr >= VIRTUAL_MEMORY_SIZE) return false;
    if (length == 0 || length > VIRTUAL_MEMORY_SIZE - addr) return false;
    Addr end = addr + ((length + KERNEL_PAGE_SIZE - 1) & ~(KERNEL_PAGE_SIZE - 1));
    klib::Vector<FileHandleInterface*> dropped;
    klib::Vector<MappedArea>& areas = this->pcb->areas;

    this->lockSpace();
    // cutting a hole into an area takes one more
    for (const MappedArea& area : areas)
    {
        if (area.start < addr && area.end > end && areas.size() >= MMAP_MAX_AREAS)
        {
            this->unlockSpace();
            return false;
        }
    }
    for (size_t i = 0; i < areas.size();)
    {
        MappedArea& area = areas[i];
        if (area.end <= addr || area.start >= end)
        {
            ++i;
        }
        else if (area.start >= addr && area.end <= end)
        {
            if (area.file != nullptr) dropped.push_back(area.file);
            areas.erase(&area);
        }
        else if (area.start >= addr)
        {
            area.offset += end - area.start;
            area.start = end;
            ++i;
        }
        else if (area.end <= end)
        {
            area.end = addr;
            ++i;
        }
        else
        {
            MappedArea rest = area;
            rest.start = end;
            rest.offset += end - area.start;
            area.end = addr;
            if (rest.file != nullptr) rest.file->retain();
            // last: it moves the areas
            areas.push_back(rest);
            ++i;
        }
    }
    this->freePages(addr / KERNEL_PAGE_SIZE, end / KERNEL_PAGE_SIZE);
    this->unlockSpace();

    LOG(VMM, INFO, "PID " + klib::toString(this->getPID()) + " munmap " + klib::toHex(addr) + ", " + klib::toString(end - addr) + " bytes");
    // closing may sleep
    for (FileHandleInterface* file : dropped) file->release();
    return true;
}

const MappedArea* Process::findArea(Addr addr) const
{
    for (const MappedArea& area : this->pcb->areas)
    {
        if (addr >= area.start && addr < area.end) return &area;
    }
    return nullptr;
}

bool Process::isExecutable(Addr addr)
{
    // segments need no lock: they only change while the process has one thread
    if (isInExecutableSegment(this->pcb->segments, addr)) return true;
    this->lockSpace();
    const MappedArea* area = this->findArea(addr);
    bool executable = area != nullptr && (area->prot & PROT_EXEC);
    this->unlockSpace();
    return executable;
}

void Process::freePage(const PTE& pte)
{
    if (pte.valid)
    {
        Addr paddr = pte.ppn * KERNEL_PAGE_SIZE;
        size_t index = K_PMM->getFrameIndex(paddr);
        if (!K_PMM->removeFrameOwner(index, this->pcb->pid)) return;
        K_PRP->onFree(index);
        K_PMM->freeFrame(paddr);
    }
    else if (pte.swapped)
    {
        K_SWAP->freeSlot(static_cast<int>(pte.ppn));
    }
}

void Process::wipeMemory()
{
    // an eviction may be writing one of the pages out
    this->lockSpace();
    // no translation of this pid may survive, the pid (asid) gets reused
    this->pcb->hwPageTable->clear();
    CSRAccess::sfenceVMAASID(static_cast<Word>(this->pcb->pid));

    // the frames of shared memory belong to its objects
    for (auto const& [vpn, pte] : *this->pcb->pageTable)
        if (!SharedMemory::contains(vpn * KERNEL_PAGE_SIZE)) this->freePage(pte);

    // clear the page table so every frame and slot is freed only once
    this->pcb->pageTable->clear();
    this->pcb->pages = 0;
    klib::Vector<MappedArea> areas = klib::move(this->pcb->areas);
    this->unlockSpace();
    for (const MappedArea& area : areas)
        if (area.file != nullptr) area.file->release();
    SharedMemory::detachAll(this->pcb->pid);
}

void Process::copyMemory(Process* parent)
{
    this->pcb->segments = parent->pcb->segments;
    this->pcb->areas = parent->pcb->areas;
    for (const MappedArea& area : this->pcb->areas)
        if (area.file != nullptr) area.file->retain();
    this->pcb->programBreak = parent->pcb->programBreak;
    this->pcb->pages = parent->pcb->pages;

    for (auto& [vpn, pte] : *parent->pcb->pageTable)
    {
        // shared memory stays shared, its frames belong to the objects
        if (!SharedMemory::contains(vpn * KERNEL_PAGE_SIZE))
        {
            if (pte.valid)
            {
                // the next access of the parent maps it again, read-only as long as it is shared
                if (pte.canWrite) K_VMM->unmapPage(parent, vpn, pte);
                K_PMM->addFrameOwner(K_PMM->getFrameIndex(pte.ppn * KERNEL_PAGE_SIZE), vpn, this->pcb->pid);
            }
            else if (pte.swapped) K_SWAP->shareSlot(static_cast<int>(pte.ppn), 1);
        }
        // after the unmap: with the D bit
        (*this->pcb->pageTable)[vpn] = pte;
    }
    SharedMemory::fork(parent->getPID(), this->pcb->pid);
}

void Process::copyFileHandles(Process* parent)
{
    this->closeFileHandles();
    // other threads of the parent may close fds
    SpinGuard guard(ProcessManager::lock);
    for (size_t fd = 0; fd < this->pcb->fdTable.size(); ++fd)
    {
        FileHandleInterface* handle = parent->pcb->fdTable[fd];
        if (handle != nullptr) handle->retain();
        this->pcb->fdTable[fd] = handle;
    }
}

void Process::claim(const klib::String& newName)
{
    this->pcb->active = true;
    this->pcb->killed = false;
    this->pcb->name = newName;
    this->pcb->instructionsExecuted = 0;
    this->pcb->nice = 0;
    this->resetSignalHandlers(false);

    // the last thread of the old process may still be leaving its kernel stack
    SpinGuard guard(Scheduler::lock);
    for (Thread* thread : this->pcb->threads) delete thread;
    this->pcb->threads.clear();
}

void Process::resetSignalHandlers(bool keepIgnored)
{
    for (Addr& handler : this->pcb->signalHandlers)
        if (!keepIgnored || handler != SIGNAL_IGNORE) handler = SIGNAL_DEFAULT;
    this->pcb->signalTrampoline = 0;
}

void Process::copySignalHandlers(const Process* parent)
{
    for (int i = 0; i < NUM_SIGNALS; ++i) this->pcb->signalHandlers[i] = parent->pcb->signalHandlers[i];
    this->pcb->signalTrampoline = parent->pcb->signalTrampoline;
}

void Process::recycle(FileHandleInterface* executable)
{
    this->replaceExecutable(executable);
    this->pcb->resetFileHandles();
}

void Process::replaceExecutable(FileHandleInterface* executable)
{
    // give back physical mem
    this->wipeMemory();

    // clear old segments
    this->pcb->segments.clear();

    // reset VM pointers
    this->pcb->programBreak = HEAP_START;

    if (this->pcb->executable != nullptr) this->pcb->executable->release();
    this->pcb->executable = executable;
}

void Process::renameAndDropThreads(const klib::String& newName)
{
    // others read the name
    SpinGuard guard(ProcessManager::lock);
    this->pcb->name = newName;

    // a finished thread may still be leaving its kernel stack
    SpinGuard schedulerGuard(Scheduler::lock);
    while (this->pcb->threads.size() > 1)
    {
        delete this->pcb->threads.back();
        this->pcb->threads.pop_back();
    }
}

void Process::discard()
{
    this->wipeMemory();
    if (this->pcb->executable != nullptr) this->pcb->executable->release();
    this->pcb->executable = nullptr;
    SpinGuard guard(ProcessManager::lock);
    // who joined it while it was loading
    this->pcb->exitWaiters.wakeAll(static_cast<Word>(this->pcb->killed ? this->pcb->exitCode : -1));
    this->pcb->active = false;
    Process::wakeSpaceWaiters();
}
