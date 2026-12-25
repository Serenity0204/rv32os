#include "Process.hpp"
#include "CSRAccess.hpp"
#include "KernelAlias.hpp"
#include "KernelHeap.hpp"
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
    if (!isInExecutableSegment(this->pcb->segments, entryPC)) return nullptr;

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
    Addr endVPN = (oldBreak + KERNEL_PAGE_SIZE - 1) / KERNEL_PAGE_SIZE;
    for (Addr vpn = (newBreak + KERNEL_PAGE_SIZE - 1) / KERNEL_PAGE_SIZE; vpn < endVPN; ++vpn)
    {
        auto it = this->pcb->pageTable->find(vpn);
        if (it == this->pcb->pageTable->end()) continue;
        K_VMM->unmapPage(this, vpn, it->second);
        if (it->second.valid || it->second.swapped) this->removePage();
        this->freePage(it->second);
        this->pcb->pageTable->erase(it);
    }
    this->unlockSpace();
    return oldBreak;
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
    this->unlockSpace();
    SharedMemory::detachAll(this->pcb->pid);
}

void Process::copyMemory(Process* parent)
{
    this->pcb->segments = parent->pcb->segments;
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
