#include "Process.hpp"
#include "CSRAccess.hpp"
#include "KernelAlias.hpp"
#include "KernelHeap.hpp"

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
    bool isExecutable = false;

    // check the passed in address is valid
    for (const Segment& seg : this->pcb->segments)
    {
        if (entryPC >= seg.vaddr && entryPC < (seg.vaddr + seg.memSize))
        {
            if (seg.flags & ELF_PF_X)
            {
                isExecutable = true;
                break;
            }
        }
    }
    if (!isExecutable) return nullptr;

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

    delete this->pcb->threads[slot];
    this->pcb->threads[slot] = thread;
    return thread;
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

int Process::createMutex()
{
    Mutex* mutex = new Mutex();
    int id = this->pcb->mutexList.size();
    this->pcb->mutexList.push_back(mutex);
    return id;
}

Mutex* Process::getMutex(int id)
{
    if (id < 0 || static_cast<size_t>(id) >= this->pcb->mutexList.size()) return nullptr;
    return this->pcb->mutexList[id];
}

void Process::releaseMutexes(Thread* thread)
{
    // release only succeeds for the owner and skips waiters that are no longer blocked
    for (Mutex* mutex : this->pcb->mutexList) mutex->release(thread);
}

int Process::addFileHandle(FileHandleInterface* handle)
{
    if (handle == nullptr) return -1;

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
    return this->pcb->fdTable[fd];
}

bool Process::closeFileHandle(int fd)
{
    if (fd < 0 || fd >= static_cast<int>(this->pcb->fdTable.size())) return false;
    FileHandleInterface* h = this->pcb->fdTable[fd];
    if (h == nullptr) return false;
    h->close();
    delete h;
    this->pcb->fdTable[fd] = nullptr;
    return true;
}

Addr Process::sbrk(int increment)
{
    Addr oldBreak = this->pcb->programBreak;
    Addr newBreak = this->pcb->programBreak + increment;

    if (newBreak < HEAP_START || newBreak > HEAP_MAX_LIMIT) return 0;
    this->pcb->programBreak = newBreak;

    // give back the whole pages between the new and the old break (none when growing)
    Addr endVPN = (oldBreak + KERNEL_PAGE_SIZE - 1) / KERNEL_PAGE_SIZE;
    for (Addr vpn = (newBreak + KERNEL_PAGE_SIZE - 1) / KERNEL_PAGE_SIZE; vpn < endVPN; ++vpn)
    {
        auto it = this->pcb->pageTable->find(vpn);
        if (it == this->pcb->pageTable->end()) continue;
        K_VMM->unmapPage(this, vpn, it->second);
        Process::freePage(it->second);
        this->pcb->pageTable->erase(it);
    }
    return oldBreak;
}

void Process::freePage(const PTE& pte)
{
    if (pte.valid)
    {
        Addr paddr = pte.ppn * KERNEL_PAGE_SIZE;
        K_PMM->freeFrame(paddr);
        K_PRP->onFree(K_PMM->getFrameIndex(paddr));
    }
    else if (pte.swapped)
    {
        K_SWAP->freeSlot(static_cast<int>(pte.ppn));
    }
}

void Process::wipeMemory()
{
    // no translation of this pid may survive, the pid (asid) gets reused
    this->pcb->hwPageTable->clear();
    CSRAccess::sfenceVMAASID(static_cast<Word>(this->pcb->pid));

    for (auto const& [vpn, pte] : *this->pcb->pageTable) Process::freePage(pte);

    // clear the page table so every frame and slot is freed only once
    this->pcb->pageTable->clear();
}

void Process::recycle(klib::String newName, FileHandleInterface* executable)
{
    // give back physical mem
    this->wipeMemory();
    this->pcb->instructionsExecuted = 0;
    this->pcb->killed = false;

    for (Thread* thread : this->pcb->threads) delete thread;
    this->pcb->threads.clear();

    // clear old segments and mutexes
    this->pcb->segments.clear();
    for (Mutex* m : this->pcb->mutexList) delete m;
    this->pcb->mutexList.clear();

    // reset FDs
    this->pcb->resetFileHandles();

    // reset VM pointers and proc name
    this->pcb->programBreak = HEAP_START;
    this->pcb->name = newName;

    if (this->pcb->executable != nullptr)
    {
        this->pcb->executable->close();
        delete this->pcb->executable;
    }
    this->pcb->executable = executable;

    // set the process to be active
    this->pcb->active = true;
}
