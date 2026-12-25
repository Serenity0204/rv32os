#include "VirtualMemoryManager.hpp"
#include "CSRAccess.hpp"
#include "Format.hpp"
#include "HAL.hpp"
#include "KernelAlias.hpp"
#include "KernelPanic.hpp"
#include "Logger.hpp"
#include "PhysMem.hpp"
#include "Stats.hpp"
#include "Utility.hpp"
#include "Vector.hpp"

// killed, or the thread that runs this is: it gets no more memory once there is none
static bool isDying(const Process* process)
{
    Thread* current = K_PROC_MANAGER->getCurrentThreadOrNull();
    return process->isKilled() || (current != nullptr && current->getProcess()->isKilled());
}

// reads and clears the A bit
static bool wasAccessed(Process* owner, Addr vpn)
{
    if (!owner->getHwPageTable()->clearAccessed(vpn)) return false;
    // a cached translation would not set it again
    CSRAccess::sfenceVMA(vpn << 12, static_cast<Word>(owner->getPID()));
    return true;
}

// locks the address space that owns the frame, unless this thread holds it already
static bool lockVictim(const FrameInfo& info, bool secondChance)
{
    int pid = info.ownerPID;
    Addr vpn = info.vpn;
    if (pid < 0) return false;
    Process* owner = K_PROC_MANAGER->processList[pid];
    if (owner->holdsSpace()) return !secondChance || !wasAccessed(owner, vpn);

    // never wait for it: its holder may be waiting for one of our frames
    if (!owner->tryLockSpace()) return false;
    // the frame may have changed hands before the lock was taken
    if (info.allocated && info.ownerPID == pid && info.vpn == vpn && (!secondChance || !wasAccessed(owner, vpn))) return true;
    owner->unlockSpaceQuietly();
    return false;
}

bool VirtualMemoryManager::handlePageFault(Thread* currentThread, Addr faultAddr)
{
    STATS.incPageFaults();

    Process* process = currentThread->getProcess();
    Addr vpn = faultAddr >> 12;

    // beyond what is paged in on demand: shared memory is always resident, so a fault there is never served
    if (faultAddr >= SHM_BASE)
    {
        LOG(KERNEL, ERROR, "Thread " + klib::toString(currentThread->getTID()) + " (PID " + klib::toString(process->getPID()) + ")" + " causes Segmentation Fault: Invalid access at " + klib::toHex(faultAddr));
        return false;
    }

    PageTable* pageTable = process->getPageTable();
    auto it = pageTable->find(vpn);

    // faulting when the pte clearly still exists, it's a permission error
    if (it != pageTable->end() && it->second.valid)
    {
        LOG(KERNEL, ERROR, "Protection Fault: Thread " + klib::toString(currentThread->getTID()) + " tried to access protected " + klib::toHex(faultAddr));
        return false;
    }

    // if in swap
    bool resident = this->handleSwapIn(process, vpn);
    // no frame for it: the swapped page must not be taken for a new one below
    // (only that: a process killed while it is loaded still gets its arguments, and create_process its pid)
    if (!resident && it != pageTable->end() && it->second.swapped) return false;

    // if it's under stack limit, allocate one physical page and set the page table entry
    if (!resident) resident = this->handleStackGrowth(process, faultAddr, vpn);

    // check for segments for lazy loading
    if (!resident) resident = this->handleLazyLoading(process, faultAddr, vpn);

    // Check if it's a valid heap access
    if (!resident) resident = this->handleHeapGrowth(process, faultAddr, vpn);

    if (resident)
    {
        this->mapPage(process, vpn, (*pageTable)[vpn]);
        return true;
    }

    // out of memory, not a bad access
    if (isDying(process)) return false;

    // If it's not stack, it's a real crash (SegFault), return false to let the handler handle it
    LOG(KERNEL, ERROR, "Thread " + klib::toString(currentThread->getTID()) + " (PID " + klib::toString(process->getPID()) + ")" + " causes Segmentation Fault: Invalid access at " + klib::toHex(faultAddr));
    return false;
}

bool VirtualMemoryManager::handleSwapIn(Process* proc, Addr vpn)
{
    auto it = proc->getPageTable()->find(vpn);
    if (it == proc->getPageTable()->end()) return false;
    PTE& pte = it->second;

    if (pte.swapped && !pte.valid)
    {
        LOG(MMU, INFO, "Swap-In VPN " + klib::toHex(vpn));
        Addr newPAddr = this->allocateFrame(proc->getPID(), vpn, false);
        if (newPAddr == 0) return false;
        int slot = static_cast<int>(pte.ppn);
        K_SWAP->swapIn(newPAddr, slot);

        STATS.incSwapIns();

        pte.ppn = newPAddr >> 12;
        pte.valid = true;
        pte.dirty = false;
        return true;
    }
    return false;
}

bool VirtualMemoryManager::handleStackGrowth(Process* proc, Addr faultAddr, Addr vpn)
{
    // not even a stack region
    if (faultAddr < STACK_REGION_BOTTOM || faultAddr >= STACK_TOP) return false;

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
        if (paddr == 0) return false;
        PTE& pte = (*proc->getPageTable())[vpn];
        pte.ppn = paddr >> 12;
        pte.valid = true;
        pte.canRead = true;
        pte.canWrite = true;
        LOG(MMU, DEBUG, "Stack Page Allocated: " + klib::toHex(faultAddr));
        return true;
    }

    LOG(MMU, WARNING, "Stack Overflow / Guard Page Hit at " + klib::toHex(faultAddr));
    return false;
}

bool VirtualMemoryManager::handleHeapGrowth(Process* proc, Addr faultAddr, Addr vpn)
{
    if (faultAddr >= HEAP_START && faultAddr < proc->getProgramBreak())
    {
        Addr paddr = this->allocateFrame(proc->getPID(), vpn);
        if (paddr == 0) return false;
        PTE& pte = (*proc->getPageTable())[vpn];
        pte.ppn = paddr >> 12;
        pte.valid = true;
        pte.canRead = true;
        pte.canWrite = true;
        LOG(MMU, DEBUG, "Heap Page Allocated: " + klib::toHex(faultAddr));
        return true;
    }
    return false;
}

bool VirtualMemoryManager::handleLazyLoading(Process* proc, Addr faultAddr, Addr vpn)
{
    bool inSegment = false;
    for (const Segment& seg : proc->getSegments())
    {
        if (faultAddr >= seg.vaddr && faultAddr - seg.vaddr < seg.memSize)
        {
            inSegment = true;
            break;
        }
    }
    if (!inSegment) return false;

    Addr paddr = this->allocateFrame(proc->getPID(), vpn);
    if (paddr == 0) return false;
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
        int filePos = static_cast<int>(seg.fileOffset + (from - segStart));
        if (file == nullptr || file->seekTo(filePos, 0) != filePos || file->read(buffer, count) != static_cast<int>(count))
        {
            LOG(MMU, ERROR, "Lazy load failed to read " + proc->getName() + " at offset " + klib::toString(filePos));
            continue;
        }
        PhysMem::copyIn(paddr + static_cast<Addr>(from - pageStart), buffer.data(), count);
    }

    // Update PTE Struct
    pte.ppn = paddr >> 12;
    pte.valid = true;

    LOG(MMU, DEBUG, "Segment Page Loaded: " + klib::toHex(pageStartVAddr));
    return true;
}

Addr VirtualMemoryManager::allocateFrame(int pid, Addr vpn, bool zero)
{
    Addr paddr = this->takeFrame(pid, zero);
    if (paddr == 0) return 0;
    size_t index = K_PMM->getFrameIndex(paddr);
    K_PMM->registerFrameOwner(index, vpn, pid);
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
        LOG(MMU, WARNING, "RAM Full. Evicting...");
        // before the scan: a release during it is not slept over
        Word releases = Process::spaceReleases();
        if (!this->evictPage(pid))
        {
            Process* process = K_PROC_MANAGER->processList[pid];
            // with swap full, waiting alone frees nothing
            if (!isDying(process) && K_SWAP->isFull()) this->killLargestProcess();
            // it must not wait: the memory it would wait for may be its own
            if (isDying(process)) return 0;
            Process::waitForSpaceRelease(releases);
        }
        info = K_PMM->allocateFrame();
    }

    // zero every fresh frame so no stale data of other processes leaks (swap-in overwrites the whole frame)
    if (zero) PhysMem::zero(info.paddr, KERNEL_PAGE_SIZE);
    STATS.incAllocatedFrames();
    return info.paddr;
}

bool VirtualMemoryManager::evictPage(int pid)
{
    // out of memory: dropping only clean pages could drop, for ever, the one the faulting instruction needs next
    if (K_SWAP->isFull()) return false;

    int found = K_PRP->findVictim(K_PMM->getFrameTable(), K_PROC_MANAGER->processList, lockVictim);
    if (found == -1) return false;

    size_t victimIndex = static_cast<size_t>(found);
    // the frame table entry is cleared by the eviction
    int owner = K_PMM->getFrameTable()[victimIndex].ownerPID;
    // taken before the page is touched: another hart may have used the last one while the victim was picked
    int slot = K_SWAP->takeSlot();
    if (slot != -1) this->evictFrame(victimIndex, slot);
    // it stays a candidate
    else K_PRP->onAllocate(victimIndex);

    if (owner != pid)
    {
        Process* process = K_PROC_MANAGER->processList[owner];
        if (slot != -1) process->unlockSpace();
        else process->unlockSpaceQuietly();
    }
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

    klib::kprintf("[KERNEL] Out of memory: killed PID %d (%s), %u KB.\n", largest->getPID(), largest->getName().c_str(), static_cast<unsigned>(most * (KERNEL_PAGE_SIZE / 1024)));
    K_PROC_MANAGER->endProcessLocked(largest, KILLED_EXIT_CODE, ProcessEnd::Kill);
}

void VirtualMemoryManager::evictFrame(size_t victimIndex, int slot)
{
    const FrameInfo& info = K_PMM->getFrameTable()[victimIndex];
    Process* process = K_PROC_MANAGER->processList[info.ownerPID];
    auto it = process->getPageTable()->find(info.vpn);
    if (it == process->getPageTable()->end()) PANIC("Victim frame has no page table entry!");
    PTE& pte = it->second;
    Addr paddr = K_PMM->getFrameAddr(victimIndex);

    // the owner must not reach the frame through a cached translation; its hardware D joins pte.dirty
    this->unmapPage(process, info.vpn, pte);

    // read only section or clean page, load from file
    if (!pte.canWrite || (!pte.dirty && !pte.swapped))
    {
        LOG(MMU, INFO, "Evicting CLEAN(CODE) page (Dropping) VPN " + klib::toHex(info.vpn));
        pte.valid = false;
        pte.swapped = false;
        pte.ppn = 0;
        process->removePage();
        K_SWAP->freeSlot(slot);
        K_PRP->onFree(victimIndex);
        K_PMM->freeFrame(paddr);
        return;
    }

    // data, stack
    LOG(MMU, INFO, "Evicting DATA page (Swapping) VPN " + klib::toHex(info.vpn));

    K_SWAP->writeSlot(slot, paddr);
    STATS.incSwapOuts();

    pte.valid = false;
    pte.swapped = true;
    pte.ppn = slot;
    pte.dirty = false;
    K_PRP->onFree(victimIndex);
    K_PMM->freeFrame(paddr);
}

void VirtualMemoryManager::mapPage(Process* process, Addr vpn, PTE& pte)
{
    Sv32PageTable* hwPageTable = process->getHwPageTable();
    Word old = hwPageTable->map(vpn, pte.ppn, pte.canRead, pte.canWrite, pte.canExecute);
    if ((old & PTE_V) && (old & PTE_D)) pte.dirty = true;
    CSRAccess::sfenceVMA(vpn << 12, static_cast<Word>(process->getPID()));
}

void VirtualMemoryManager::unmapPage(Process* process, Addr vpn, PTE& pte)
{
    Sv32PageTable* hwPageTable = process->getHwPageTable();
    Word old = hwPageTable->unmap(vpn);
    if ((old & PTE_V) && (old & PTE_D)) pte.dirty = true;
    CSRAccess::sfenceVMA(vpn << 12, static_cast<Word>(process->getPID()));
}
