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

bool VirtualMemoryManager::handlePageFault(Thread* currentThread, Addr faultAddr)
{
    STATS.incPageFaults();

    Process* process = currentThread->getProcess();
    Addr vpn = faultAddr >> 12;

    // beyond the user address space: the page table pool only covers VIRTUAL_MEMORY_SIZE
    if (faultAddr >= VIRTUAL_MEMORY_SIZE)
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

    // if it's under stack limit, allocate one physical page and set the page table entry
    if (!resident) resident = this->handleStackGrowth(process, faultAddr, vpn);

    // check for segments for lazy loading
    if (!resident) resident = this->handleLazyLoading(process, faultAddr, vpn);

    // Check if it's a valid heap access
    if (!resident) resident = this->handleHeapGrowth(process, faultAddr, vpn);

    // resident now (also for copyToGuest demand paging): install the leaf so the walker finds it
    if (resident)
    {
        this->mapPage(process, vpn, (*pageTable)[vpn]);
        return true;
    }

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
        int slot = static_cast<int>(pte.ppn);
        // DMA the swap block straight into the frame
        K_SWAP->swapIn(newPAddr, slot);

        STATS.incSwapIns();

        pte.ppn = newPAddr >> 12;
        pte.valid = true;
        pte.referenced = true;
        pte.dirty = false;
        return true;
    }
    return false;
}

bool VirtualMemoryManager::handleStackGrowth(Process* proc, Addr faultAddr, Addr vpn)
{
    // not even a stack region
    if (faultAddr < STACK_REGION_BOTTOM || faultAddr >= STACK_TOP) return false;

    for (Thread* t : proc->getThreads())
    {
        Addr stackTop = t->getStackTop();
        size_t stackSize = (t->getTID() == 0) ? MAIN_STACK_SIZE : THREAD_STACK_SIZE;
        Addr stackBottom = stackTop - stackSize;

        if (faultAddr >= stackBottom && faultAddr < stackTop)
        {
            Addr paddr = this->allocateFrame(proc->getPID(), vpn);
            PTE& pte = (*proc->getPageTable())[vpn];
            pte.ppn = paddr >> 12;
            pte.valid = true;
            pte.canRead = true;
            pte.canWrite = true;
            pte.referenced = true;
            LOG(MMU, DEBUG, "Stack Page Allocated: " + klib::toHex(faultAddr));
            return true;
        }
    }

    LOG(MMU, WARNING, "Stack Overflow / Guard Page Hit at " + klib::toHex(faultAddr));
    return false;
}

bool VirtualMemoryManager::handleHeapGrowth(Process* proc, Addr faultAddr, Addr vpn)
{
    if (faultAddr >= HEAP_START && faultAddr < proc->getProgramBreak())
    {
        Addr paddr = this->allocateFrame(proc->getPID(), vpn);
        PTE& pte = (*proc->getPageTable())[vpn];
        pte.ppn = paddr >> 12;
        pte.valid = true;
        pte.canRead = true;
        pte.canWrite = true;
        pte.referenced = true;
        LOG(MMU, DEBUG, "Heap Page Allocated: " + klib::toHex(faultAddr));
        return true;
    }
    return false;
}

bool VirtualMemoryManager::handleLazyLoading(Process* proc, Addr faultAddr, Addr vpn)
{
    // only a fault inside a segment loads its page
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
    Addr pageStartVAddr = vpn * KERNEL_PAGE_SIZE;
    PTE& pte = (*proc->getPageTable())[vpn];

    // segments need not be page aligned and several may share this page:
    // copy the file bytes of each one into place, the rest stays zero (BSS, gaps)
    klib::Vector<Byte> buffer;
    for (const Segment& seg : proc->getSegments())
    {
        uint64_t segStart = seg.vaddr;
        uint64_t segEnd = segStart + seg.memSize;
        uint64_t pageStart = pageStartVAddr;
        uint64_t pageEnd = pageStart + KERNEL_PAGE_SIZE;
        if (seg.memSize == 0 || segEnd <= pageStart || segStart >= pageEnd) continue;

        // permissions of every segment on the page
        if (seg.flags & ELF_PF_R) pte.canRead = true;
        if (seg.flags & ELF_PF_W) pte.canWrite = true;
        if (seg.flags & ELF_PF_X) pte.canExecute = true;

        // file backed part of the segment inside this page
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
    pte.referenced = true;

    LOG(MMU, DEBUG, "Segment Page Loaded: " + klib::toHex(pageStartVAddr));
    return true;
}

Addr VirtualMemoryManager::allocateFrame(int pid, Addr vpn, bool zero)
{
    FrameAllocInfo info = K_PMM->allocateFrame();

    // full, must evict and try again
    if (!info.status)
    {
        LOG(MMU, WARNING, "RAM Full. Evicting...");
        this->evictPage();
        info = K_PMM->allocateFrame();
        if (!info.status) PANIC("Out of memory after eviction!");
    }

    // zero every fresh frame so no stale data of other processes leaks (swap-in overwrites the whole frame)
    if (zero) PhysMem::zero(info.paddr, KERNEL_PAGE_SIZE);

    size_t index = K_PMM->getFrameIndex(info.paddr);
    K_PMM->registerFrameOwner(index, vpn, pid);
    K_PRP->onAllocate(index);
    STATS.incAllocatedFrames();
    return info.paddr;
}

void VirtualMemoryManager::evictPage()
{
    int found = K_PRP->findVictim(K_PMM->getFrameTable(), K_PROC_MANAGER->processList);

    // cannot find victim frame, something wrong
    if (found == -1) PANIC("OOM and no victim frame found!");

    size_t victimIndex = static_cast<size_t>(found);
    const FrameInfo& info = K_PMM->getFrameTable()[victimIndex];
    Process* process = K_PROC_MANAGER->processList[info.ownerPID];
    auto it = process->getPageTable()->find(info.vpn);
    if (it == process->getPageTable()->end()) PANIC("Victim frame has no page table entry!");
    PTE& pte = it->second;
    Addr paddr = K_PMM->getFrameAddr(victimIndex);

    // the owner (running or not) must not reach the frame through a cached translation; its hardware D joins pte.dirty for the check below
    this->unmapPage(process, info.vpn, pte);

    // read only section or clean page, load from file
    if (!pte.canWrite || (!pte.dirty && !pte.swapped))
    {
        LOG(MMU, INFO, "Evicting CLEAN(CODE) page (Dropping) VPN " + klib::toHex(info.vpn));
        pte.valid = false;
        pte.swapped = false;
        pte.ppn = 0;
        K_PMM->freeFrame(paddr);
        K_PRP->onFree(victimIndex);
        return;
    }

    // data, stack
    LOG(MMU, INFO, "Evicting DATA page (Swapping) VPN " + klib::toHex(info.vpn));

    // DMA the frame to a swap slot
    int slot = K_SWAP->swapOut(paddr);
    STATS.incSwapOuts();
    if (slot == -1) PANIC("Swap Full!");

    pte.valid = false;
    pte.swapped = true;
    pte.ppn = slot;
    pte.dirty = false;
    K_PMM->freeFrame(paddr);
    K_PRP->onFree(victimIndex);
}

void VirtualMemoryManager::mapPage(Process* process, Addr vpn, PTE& pte)
{
    Sv32PageTable* hwPageTable = process->getHwPageTable();
    if (hwPageTable->isDirty(vpn)) pte.dirty = true;
    pte.referenced = true;
    hwPageTable->map(vpn, pte.ppn, pte.canRead, pte.canWrite, pte.canExecute);
    CSRAccess::sfenceVMA(vpn << 12, static_cast<Word>(process->getPID()));
}

void VirtualMemoryManager::unmapPage(Process* process, Addr vpn, PTE& pte)
{
    Sv32PageTable* hwPageTable = process->getHwPageTable();
    if (hwPageTable->isDirty(vpn)) pte.dirty = true;
    hwPageTable->unmap(vpn);
    CSRAccess::sfenceVMA(vpn << 12, static_cast<Word>(process->getPID()));
}
