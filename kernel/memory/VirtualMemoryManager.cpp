#include "VirtualMemoryManager.hpp"
#include "CSRAccess.hpp"
#include "Format.hpp"
#include "HAL.hpp"
#include "KernelAlias.hpp"
#include "KernelPanic.hpp"
#include "Logger.hpp"
#include "PhysMem.hpp"
#include "SharedMemory.hpp"
#include "Stats.hpp"
#include "Utility.hpp"
#include "Vector.hpp"

bool VirtualMemoryManager::isDying(const Process* process)
{
    Thread* current = K_PROC_MANAGER->getCurrentThreadOrNull();
    return process->isKilled() || (current != nullptr && current->getProcess()->isKilled());
}

static bool isOwner(Word owners, int pid)
{
    return (owners & (1u << pid)) != 0;
}

// for the log
static klib::String ownerList(Word owners)
{
    klib::String list;
    for (int pid = 0; pid < MAX_PROCESS; ++pid)
    {
        if (!isOwner(owners, pid)) continue;
        if (!list.empty()) list += ",";
        list += klib::toString(pid);
    }
    return list;
}

// reads and clears the A bit of every owner
static bool wasAccessed(Word owners, Addr vpn)
{
    bool accessed = false;
    for (int pid = 0; pid < MAX_PROCESS; ++pid)
    {
        if (!isOwner(owners, pid) || !K_PROC_MANAGER->processList[pid]->getHwPageTable()->clearAccessed(vpn)) continue;
        // a cached translation would not set it again
        CSRAccess::sfenceVMA(vpn << 12, static_cast<Word>(pid));
        accessed = true;
    }
    return accessed;
}

// the processes whose address space this thread holds
static Word heldSpaces()
{
    Word held = 0;
    for (int pid = 0; pid < MAX_PROCESS; ++pid)
        if (K_PROC_MANAGER->processList[pid]->holdsSpace()) held |= 1u << pid;
    return held;
}

// freed: a frame was, so those who wait for memory are woken
static void unlockSpaces(Word spaces, bool freed)
{
    for (int pid = 0; pid < MAX_PROCESS; ++pid)
    {
        if (!isOwner(spaces, pid)) continue;
        Process* process = K_PROC_MANAGER->processList[pid];
        if (freed) process->unlockSpace();
        else process->unlockSpaceQuietly();
    }
}

// locks the address spaces of all owners of the frame, except those this thread holds already
static bool lockVictim(const FrameInfo& info, bool secondChance)
{
    Word owners = info.owners;
    Addr vpn = info.vpn;
    if (owners == 0) return false;

    Word taken = 0;
    bool locked = true;
    for (int pid = 0; pid < MAX_PROCESS && locked; ++pid)
    {
        if (!isOwner(owners, pid)) continue;
        Process* owner = K_PROC_MANAGER->processList[pid];
        if (owner->holdsSpace()) continue;
        // never wait for it: its holder may be waiting for one of our frames
        locked = owner->tryLockSpace();
        if (locked) taken |= 1u << pid;
    }
    // the frame may have changed hands before the locks were taken
    if (locked && info.allocated && info.owners == owners && info.vpn == vpn && (!secondChance || !wasAccessed(owners, vpn))) return true;
    unlockSpaces(taken, false);
    return false;
}

static PTE& victimPTE(int pid, Addr vpn)
{
    PageTable* pageTable = K_PROC_MANAGER->processList[pid]->getPageTable();
    auto it = pageTable->find(vpn);
    if (it == pageTable->end()) PANIC("Victim frame has no page table entry!");
    return it->second;
}

bool VirtualMemoryManager::handlePageFault(Thread* currentThread, Addr faultAddr)
{
    STATS.incPageFaults();

    Process* process = currentThread->getProcess();
    Addr vpn = faultAddr >> 12;

    // beyond what is paged in on demand: shared memory is always resident, so a fault there is never served
    if (SharedMemory::contains(faultAddr) || faultAddr >= VIRTUAL_MEMORY_SIZE)
    {
        LOG(VMM, ERROR, "Thread " + klib::toString(currentThread->getTID()) + " (PID " + klib::toString(process->getPID()) + ")" + " causes Segmentation Fault: Invalid access at " + klib::toHex(faultAddr));
        return false;
    }

    PageTable* pageTable = process->getPageTable();
    auto it = pageTable->find(vpn);

    // faulting when the pte clearly still exists, it's a permission error
    if (it != pageTable->end() && it->second.valid)
    {
        LOG(VMM, ERROR, "Protection Fault: Thread " + klib::toString(currentThread->getTID()) + " tried to access protected " + klib::toHex(faultAddr));
        return false;
    }

    // if in swap
    Fault fault = this->handleSwapIn(process, vpn);

    // above shared memory only mmap areas count
    if (fault == Fault::NotMine && faultAddr >= MMAP_BASE) fault = this->handleMapping(process, faultAddr, vpn);

    // if it's under stack limit, allocate one physical page and set the page table entry
    if (fault == Fault::NotMine) fault = this->handleStackGrowth(process, faultAddr, vpn);

    // check for segments for lazy loading
    if (fault == Fault::NotMine) fault = this->handleLazyLoading(process, faultAddr, vpn);

    // Check if it's a valid heap access
    if (fault == Fault::NotMine) fault = this->handleHeapGrowth(process, faultAddr, vpn);

    // (a process killed while it is loaded still gets its arguments, and create_process its pid)
    if (fault == Fault::Done)
    {
        this->mapPage(process, vpn, (*pageTable)[vpn]);
        return true;
    }

    // out of memory, not a bad access
    if (isDying(process)) return false;
    if (fault == Fault::NoFrame) return true;

    // If it's not stack, it's a real crash (SegFault), return false to let the handler handle it
    LOG(VMM, ERROR, "Thread " + klib::toString(currentThread->getTID()) + " (PID " + klib::toString(process->getPID()) + ")" + " causes Segmentation Fault: Invalid access at " + klib::toHex(faultAddr));
    return false;
}

VirtualMemoryManager::Fault VirtualMemoryManager::handleSwapIn(Process* proc, Addr vpn)
{
    auto it = proc->getPageTable()->find(vpn);
    if (it == proc->getPageTable()->end()) return Fault::NotMine;
    if (it->second.swapped && !it->second.valid)
    {
        LOG(SWAP, INFO, "Swap-In VPN " + klib::toHex(vpn) + " (PID " + klib::toString(proc->getPID()) + ")");
        Addr newPAddr = this->allocateFrame(proc->getPID(), vpn, false);
        if (newPAddr == 0) return Fault::NoFrame;
        // the eviction for the frame may have moved the entry
        PTE& entry = proc->getPageTable()->find(vpn)->second;
        int slot = static_cast<int>(entry.ppn);
        K_SWAP->swapIn(newPAddr, slot);

        STATS.incSwapIns();

        entry.ppn = newPAddr >> 12;
        entry.valid = true;
        entry.dirty = false;
        return Fault::Done;
    }
    return Fault::NotMine;
}

VirtualMemoryManager::Fault VirtualMemoryManager::handleStackGrowth(Process* proc, Addr faultAddr, Addr vpn)
{
    // not even a stack region
    if (faultAddr < STACK_REGION_BOTTOM || faultAddr >= STACK_TOP) return Fault::NotMine;

    bool inStack = false;
    {
        // another thread of the process may be adding one
        SpinGuard guard(ProcessManager::lock);
        for (Thread* t : proc->getThreads())
        {
            Addr stackTop = t->getStackTop();
            size_t stackSize = (t->getTID() == 0) ? MAIN_STACK_SIZE : THREAD_STACK_SIZE;
            Addr stackBottom = stackTop - stackSize;
            if (faultAddr >= stackBottom && faultAddr < stackTop) inStack = true;
        }
    }

    if (inStack)
    {
        Addr paddr = this->allocateFrame(proc->getPID(), vpn);
        if (paddr == 0) return Fault::NoFrame;
        PTE& pte = (*proc->getPageTable())[vpn];
        pte.ppn = paddr >> 12;
        pte.valid = true;
        pte.canRead = true;
        pte.canWrite = true;
        LOG(VMM, DEBUG, "Stack Page Allocated: " + klib::toHex(faultAddr) + " (PID " + klib::toString(proc->getPID()) + ")");
        return Fault::Done;
    }

    LOG(VMM, WARNING, "Stack Overflow / Guard Page Hit at " + klib::toHex(faultAddr) + " (PID " + klib::toString(proc->getPID()) + ")");
    return Fault::NotMine;
}

VirtualMemoryManager::Fault VirtualMemoryManager::handleHeapGrowth(Process* proc, Addr faultAddr, Addr vpn)
{
    if (faultAddr >= HEAP_START && faultAddr < proc->getProgramBreak())
    {
        Addr paddr = this->allocateFrame(proc->getPID(), vpn);
        if (paddr == 0) return Fault::NoFrame;
        PTE& pte = (*proc->getPageTable())[vpn];
        pte.ppn = paddr >> 12;
        pte.valid = true;
        pte.canRead = true;
        pte.canWrite = true;
        LOG(VMM, DEBUG, "Heap Page Allocated: " + klib::toHex(faultAddr) + " (PID " + klib::toString(proc->getPID()) + ")");
        return Fault::Done;
    }
    return Fault::NotMine;
}

VirtualMemoryManager::Fault VirtualMemoryManager::handleLazyLoading(Process* proc, Addr faultAddr, Addr vpn)
{
    // not where mappings are, whatever the file says
    if (faultAddr >= SHM_BASE) return Fault::NotMine;

    bool inSegment = false;
    for (const Segment& seg : proc->getSegments())
    {
        if (faultAddr >= seg.vaddr && faultAddr - seg.vaddr < seg.memSize)
        {
            inSegment = true;
            break;
        }
    }
    if (!inSegment) return Fault::NotMine;

    Addr paddr = this->allocateFrame(proc->getPID(), vpn);
    if (paddr == 0) return Fault::NoFrame;
    Addr pageStartVAddr = vpn * KERNEL_PAGE_SIZE;
    PTE& pte = (*proc->getPageTable())[vpn];

    // segments need not be page aligned and several may share this page
    klib::Vector<Byte> buffer;
    for (const Segment& seg : proc->getSegments())
    {
        uint64_t segStart = seg.vaddr;
        uint64_t segEnd = segStart + seg.memSize;
        uint64_t pageStart = pageStartVAddr;
        uint64_t pageEnd = pageStart + KERNEL_PAGE_SIZE;
        if (seg.memSize == 0 || segEnd <= pageStart || segStart >= pageEnd) continue;

        if (seg.flags & ELF_PF_R) pte.canRead = true;
        if (seg.flags & ELF_PF_W) pte.canWrite = true;
        if (seg.flags & ELF_PF_X) pte.canExecute = true;

        uint64_t fileEnd = klib::min(segStart + seg.fileSize, segEnd);
        uint64_t from = klib::max(segStart, pageStart);
        uint64_t to = klib::min(fileEnd, pageEnd);
        if (from >= to) continue;

        size_t count = static_cast<size_t>(to - from);
        FileHandleInterface* file = proc->getExecutable();
        size_t filePos = static_cast<size_t>(seg.fileOffset + (from - segStart));
        buffer.resize(count);
        if (file == nullptr || file->readAt(filePos, buffer.data(), count) != static_cast<int>(count))
        {
            LOG(VMM, ERROR, "Lazy load failed to read " + proc->getName() + " at offset " + klib::toString(filePos));
            continue;
        }
        PhysMem::copyIn(paddr + static_cast<Addr>(from - pageStart), buffer.data(), count);
    }

    // Update PTE Struct
    pte.ppn = paddr >> 12;
    pte.valid = true;

    LOG(VMM, DEBUG, "Segment Page Loaded: " + klib::toHex(pageStartVAddr) + " (PID " + klib::toString(proc->getPID()) + ")");
    return Fault::Done;
}

VirtualMemoryManager::Fault VirtualMemoryManager::handleMapping(Process* proc, Addr faultAddr, Addr vpn)
{
    const MappedArea* area = proc->findArea(faultAddr);
    // without any permission there is never a page: its leaf would read as a page table pointer
    if (area == nullptr || area->prot == PROT_NONE) return Fault::NotMine;

    Addr paddr = this->allocateFrame(proc->getPID(), vpn);
    if (paddr == 0) return Fault::NoFrame;
    PTE& pte = (*proc->getPageTable())[vpn];
    if (area->file != nullptr)
    {
        // past the end of the file the frame stays zero
        klib::Vector<Byte> buffer(KERNEL_PAGE_SIZE);
        int count = area->file->readAt(area->offset + (vpn * KERNEL_PAGE_SIZE - area->start), buffer.data(), buffer.size());
        if (count > 0) PhysMem::copyIn(paddr, buffer.data(), count);
    }
    pte.ppn = paddr >> 12;
    pte.valid = true;
    // the hardware has no write-only pages
    pte.canRead = (area->prot & (PROT_READ | PROT_WRITE)) != 0;
    pte.canWrite = (area->prot & PROT_WRITE) != 0;
    pte.canExecute = (area->prot & PROT_EXEC) != 0;
    LOG(VMM, DEBUG, "Mapped Page Loaded: " + klib::toHex(faultAddr) + " (PID " + klib::toString(proc->getPID()) + ")");
    return Fault::Done;
}

Addr VirtualMemoryManager::allocateFrame(int pid, Addr vpn, bool zero)
{
    Addr paddr = this->takeFrame(pid, zero);
    if (paddr == 0) return 0;
    size_t index = K_PMM->getFrameIndex(paddr);
    K_PMM->addFrameOwner(index, vpn, pid);
    K_PRP->onAllocate(index);
    // a zeroed frame is a new page, a swapped in one was counted already
    if (zero) K_PROC_MANAGER->processList[pid]->addPage();
    return paddr;
}

Addr VirtualMemoryManager::takeFrame(int pid, bool zero)
{
    FrameAllocInfo info = K_PMM->allocateFrame();

    // full, must evict and try again: another thread may take a freed frame first
    while (!info.status)
    {
        LOG(PMM, WARNING, "No free frame for PID " + klib::toString(pid) + ", evicting");
        if (!this->evictPage())
        {
            Process* process = K_PROC_MANAGER->processList[pid];
            // with swap full, waiting alone frees nothing
            if (!isDying(process) && K_SWAP->isFull()) this->killLargestProcess();
            // a dying one must not wait: the memory it would wait for may be its own
            if (!isDying(process)) this->makeRoom(process);
            return 0;
        }
        info = K_PMM->allocateFrame();
    }

    // zero every fresh frame so no stale data of other processes leaks (swap-in overwrites the whole frame)
    if (zero) PhysMem::zero(info.paddr, KERNEL_PAGE_SIZE);
    STATS.incAllocatedFrames();
    return info.paddr;
}

void VirtualMemoryManager::makeRoom(Process* process)
{
    // whoever shares a frame with this process can evict it only without this lock
    process->unlockSpace();
    this->roomLock.acquire();
    process->lockSpace();
    while (!isDying(process))
    {
        // before the scan: a release during it is not slept over
        Word releases = Process::spaceReleases();
        if (this->evictPage() || K_PMM->hasFreeFrame()) break;
        bool full = K_SWAP->isFull();
        if (full) this->killLargestProcess();
        if (isDying(process)) break;
        // quietly: this thread's own unlock must not wake it
        process->unlockSpaceQuietly();
        // with swap full only an ending process helps, and that one may have a thread that waits for roomLock
        if (full) this->roomLock.release();
        Process::waitForSpaceRelease(releases);
        if (full) this->roomLock.acquire();
        process->lockSpace();
    }
    this->roomLock.release();
}

bool VirtualMemoryManager::breakSharing(Process* process, Addr vpn)
{
    int pid = process->getPID();
    PageTable* pageTable = process->getPageTable();
    Addr shared = pageTable->find(vpn)->second.ppn * KERNEL_PAGE_SIZE;
    Addr copy = this->takeFrame(pid, false);
    if (copy == 0) return !isDying(process);

    // the eviction for the copy may have taken this very page
    auto it = pageTable->find(vpn);
    if (it == pageTable->end() || !it->second.valid || it->second.ppn * KERNEL_PAGE_SIZE != shared)
    {
        K_PMM->freeFrame(copy);
        return true;
    }
    PTE& pte = it->second;
    PhysMem::copy(copy, shared, KERNEL_PAGE_SIZE);
    size_t index = K_PMM->getFrameIndex(copy);
    K_PMM->addFrameOwner(index, vpn, pid);
    K_PRP->onAllocate(index);
    pte.ppn = copy >> 12;
    this->mapPage(process, vpn, pte);

    // only now: no translation leads to the old frame any more
    size_t old = K_PMM->getFrameIndex(shared);
    if (K_PMM->removeFrameOwner(old, pid))
    {
        K_PRP->onFree(old);
        K_PMM->freeFrame(shared);
    }
    LOG(VMM, INFO, "Copy-on-write: PID " + klib::toString(pid) + " got its own copy of VPN " + klib::toHex(vpn));
    return true;
}

bool VirtualMemoryManager::isShared(const PTE& pte) const
{
    return K_PMM->isShared(K_PMM->getFrameIndex(pte.ppn * KERNEL_PAGE_SIZE));
}

bool VirtualMemoryManager::evictPage()
{
    // out of memory: dropping only clean pages could drop, for ever, the one the faulting instruction needs next
    if (K_SWAP->isFull()) return false;

    // what the search locks on top of these is given back here
    Word held = heldSpaces();
    int found = K_PRP->findVictim(K_PMM->getFrameTable(), K_PROC_MANAGER->processList, lockVictim);
    if (found == -1) return false;

    size_t victimIndex = static_cast<size_t>(found);
    // the frame table entry is cleared by the eviction
    Word locked = K_PMM->getFrameTable()[victimIndex].owners & ~held;
    // taken before the page is touched: another hart may have used the last one while the victim was picked
    int slot = K_SWAP->takeSlot();
    if (slot != -1) this->evictFrame(victimIndex, slot);
    // it stays a candidate
    else K_PRP->onAllocate(victimIndex);

    unlockSpaces(locked, slot != -1);
    return slot != -1;
}

void VirtualMemoryManager::killLargestProcess()
{
    // one hart at a time picks: the next one finds the killed process
    SpinGuard guard(ProcessManager::lock);
    Process* largest = nullptr;
    size_t most = 0;
    for (Process* process : K_PROC_MANAGER->processList)
    {
        if (!process->isActive()) continue;
        // one is still on its way to release its memory
        if (process->isKilled()) return;

        // resident pages and swap slots; its page table may be changing
        size_t pages = process->getPages();
        if (pages > most)
        {
            largest = process;
            most = pages;
        }
    }
    if (largest == nullptr) PANIC("Out of memory and no process to kill!");

    LOG(PMM, WARNING, "Out of memory: killing PID " + klib::toString(largest->getPID()) + " (" + largest->getName() + ")");
    klib::kprintf("[KERNEL] Out of memory: killed PID %d (%s), %u KB.\n", largest->getPID(), largest->getName().c_str(), static_cast<unsigned>(most * (KERNEL_PAGE_SIZE / 1024)));
    K_PROC_MANAGER->endProcessLocked(largest, KILLED_EXIT_CODE, ProcessEnd::Kill);
}

void VirtualMemoryManager::evictFrame(size_t victimIndex, int slot)
{
    const FrameInfo& info = K_PMM->getFrameTable()[victimIndex];
    Word owners = info.owners;
    Addr vpn = info.vpn;
    Addr paddr = K_PMM->getFrameAddr(victimIndex);

    // no owner may reach the frame through a cached translation; its hardware D joins pte.dirty
    // dropped, to be loaded from the file again, unless an owner has it as a read-write page that was written
    bool drop = true;
    int users = 0;
    for (int pid = 0; pid < MAX_PROCESS; ++pid)
    {
        if (!isOwner(owners, pid)) continue;
        PTE& pte = victimPTE(pid, vpn);
        this->unmapPage(K_PROC_MANAGER->processList[pid], vpn, pte);
        if (pte.canWrite && (pte.dirty || pte.swapped)) drop = false;
        users++;
    }

    if (drop)
    {
        // read only section or clean page
        LOG(SWAP, INFO, "Evicting clean page (dropping) VPN " + klib::toHex(vpn) + " (PID " + ownerList(owners) + ")");
        K_SWAP->freeSlot(slot);
    }
    else
    {
        // data, stack
        LOG(SWAP, INFO, "Evicting dirty page (swapping out) VPN " + klib::toHex(vpn) + " (PID " + ownerList(owners) + ")");
        K_SWAP->shareSlot(slot, users - 1);
        K_SWAP->writeSlot(slot, paddr);
        STATS.incSwapOuts();
    }

    for (int pid = 0; pid < MAX_PROCESS; ++pid)
    {
        if (!isOwner(owners, pid)) continue;
        PTE& pte = victimPTE(pid, vpn);
        pte.valid = false;
        pte.swapped = !drop;
        pte.ppn = drop ? 0 : slot;
        if (!drop)
        {
            pte.dirty = false;
            continue;
        }
        K_PROC_MANAGER->processList[pid]->removePage();
        // the area says all about such a page: keeping entries would let the tables outgrow kernel memory
        if (vpn >= MMAP_BASE / KERNEL_PAGE_SIZE) K_PROC_MANAGER->processList[pid]->getPageTable()->erase(vpn);
    }
    K_PRP->onFree(victimIndex);
    K_PMM->freeFrame(paddr);
}

void VirtualMemoryManager::mapPage(Process* process, Addr vpn, PTE& pte)
{
    Sv32PageTable* hwPageTable = process->getHwPageTable();
    // a shared frame stays read-only: the first write gets a copy
    Word old = hwPageTable->map(vpn, pte.ppn, pte.canRead, pte.canWrite && !this->isShared(pte), pte.canExecute);
    if ((old & PTE_V) && (old & PTE_D)) pte.dirty = true;
    CSRAccess::sfenceVMA(vpn << 12, static_cast<Word>(process->getPID()));
    // the same frame as before, no longer read-only: nobody shares it any more
    if ((old & PTE_V) && !(old & PTE_W) && (old >> PTE_PPN_SHIFT) == pte.ppn && pte.canWrite && !this->isShared(pte))
        LOG(VMM, DEBUG, "Page writable again: VPN " + klib::toHex(vpn) + " (PID " + klib::toString(process->getPID()) + ")");
}

void VirtualMemoryManager::unmapPage(Process* process, Addr vpn, PTE& pte)
{
    Sv32PageTable* hwPageTable = process->getHwPageTable();
    Word old = hwPageTable->unmap(vpn);
    if ((old & PTE_V) && (old & PTE_D)) pte.dirty = true;
    CSRAccess::sfenceVMA(vpn << 12, static_cast<Word>(process->getPID()));
}
