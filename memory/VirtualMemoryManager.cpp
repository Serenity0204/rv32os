#include "VirtualMemoryManager.hpp"
#include "HAL.hpp"
#include "KernelAlias.hpp"
#include "KernelPanic.hpp"
#include "Logger.hpp"
#include "Stats.hpp"
#include "Utils.hpp"
#include <fstream>

bool VirtualMemoryManager::handlePageFault(Addr faultAddr)
{
    STATS.incPageFaults();
    Thread* currentThread = K_PROC_MANAGER->getCurrentThread();

    Process* process = currentThread->getProcess();
    Addr vpn = faultAddr >> 12;
    PageTable* pageTable = process->getPageTable();
    auto it = pageTable->find(vpn);

    // faulting when the pte clearly still exists, it's a permission error
    if (it != pageTable->end() && it->second.valid)
    {
        LOG(KERNEL, ERROR, "Protection Fault: Thread " + std::to_string(currentThread->getTid()) + " tried to access protected " + Utils::toHex(faultAddr));
        return false;
    }

    // if in swap
    if (this->handleSwapIn(process, vpn)) return true;

    // if it's under stack limit, allocate one physical page and set the page table entry
    if (this->handleStackGrowth(process, faultAddr, vpn)) return true;

    // check for segments for lazy loading
    if (this->handleLazyLoading(process, faultAddr, vpn)) return true;

    // Check if it's a valid heap access
    if (this->handleHeapGrowth(process, faultAddr, vpn)) return true;
    // If it's not stack, it's a real crash (SegFault), return false to let the handler handle it
    LOG(KERNEL, ERROR, "Thread " + std::to_string(currentThread->getTid()) + " (PID " + std::to_string(process->getPid()) + ")" + " causes Segmentation Fault: Invalid access at " + Utils::toHex(faultAddr));
    return false;
}

bool VirtualMemoryManager::handleSwapIn(Process* proc, Addr vpn)
{
    auto it = proc->getPageTable()->find(vpn);
    if (it == proc->getPageTable()->end()) return false;
    PTE& pte = it->second;

    if (pte.swapped && !pte.valid)
    {
        LOG(MMU, INFO, "Swap-In VPN " + Utils::toHex(vpn));
        Addr newPAddr = this->allocateFrame(proc->getPid(), vpn);
        std::vector<Byte> buffer(KERNEL_PAGE_SIZE);
        int slot = static_cast<int>(pte.ppn);
        K_SWAP->swapIn(buffer, slot);

        // store the swap data back to physical memory
        for (Addr i = 0; i < KERNEL_PAGE_SIZE; ++i)
            K_PMM->store(newPAddr + i, 1, buffer[i]);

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
        size_t stackSize = (t->getTid() == 0) ? MAIN_STACK_SIZE : THREAD_STACK_SIZE;
        Addr stackBottom = stackTop - stackSize;

        if (faultAddr >= stackBottom && faultAddr < stackTop)
        {
            Addr paddr = this->allocateFrame(proc->getPid(), vpn);
            PTE& pte = (*proc->getPageTable())[vpn];
            pte.ppn = paddr >> 12;
            pte.valid = true;
            pte.canRead = true;
            pte.canWrite = true;
            pte.referenced = true;
            LOG(MMU, DEBUG, "Stack Page Allocated: " + Utils::toHex(faultAddr));
            return true;
        }
    }

    LOG(MMU, WARNING, "Stack Overflow / Guard Page Hit at " + Utils::toHex(faultAddr));
    return false;
}

bool VirtualMemoryManager::handleHeapGrowth(Process* proc, Addr faultAddr, Addr vpn)
{
    if (faultAddr >= HEAP_START && faultAddr < proc->getProgramBreak())
    {
        Addr paddr = this->allocateFrame(proc->getPid(), vpn);
        PTE& pte = (*proc->getPageTable())[vpn];
        pte.ppn = paddr >> 12;
        pte.valid = true;
        pte.canRead = true;
        pte.canWrite = true;
        pte.referenced = true;
        LOG(MMU, DEBUG, "Heap Page Allocated: " + Utils::toHex(faultAddr));
        return true;
    }
    return false;
}

bool VirtualMemoryManager::handleLazyLoading(Process* proc, Addr faultAddr, Addr vpn)
{
    for (const Segment& seg : proc->getSegments())
    {
        // if fault within this segment
        if (faultAddr >= seg.vaddr && faultAddr < seg.vaddr + seg.memSize)
        {
            Addr paddr = this->allocateFrame(proc->getPid(), vpn);
            // Calculate offsets
            Addr pageStartVAddr = vpn * KERNEL_PAGE_SIZE;
            size_t offsetInSegment = pageStartVAddr - seg.vaddr;
            size_t filePos = seg.fileOffset + offsetInSegment;

            std::vector<char> buffer(KERNEL_PAGE_SIZE, 0);
            // Logic: Read from file if within fileSize; otherwise 0 (BSS)
            if (offsetInSegment < seg.fileSize)
            {
                size_t bytesToRead = std::min((size_t)KERNEL_PAGE_SIZE, seg.fileSize - offsetInSegment);
                std::ifstream file(proc->getName(), std::ios::binary);

                file.seekg(filePos);
                file.read(buffer.data(), bytesToRead);
                STATS.incDiskReads();
            }

            // Write directly to Physical RAM
            for (size_t i = 0; i < KERNEL_PAGE_SIZE; i++)
                K_PMM->store(paddr + i, 1, static_cast<Word>(buffer[i]));

            // Update PTE Struct
            PTE& pte = (*proc->getPageTable())[vpn];
            pte.ppn = paddr >> 12;
            pte.valid = true;
            pte.referenced = true;
            // Set R/W/X permissions
            PTE::setPTEFlagsFromElf(pte, seg.flags);

            LOG(MMU, DEBUG, "Segment Page Loaded: " + Utils::toHex(pageStartVAddr));
            return true;
        }
    }
    return false;
}

Addr VirtualMemoryManager::allocateFrame(int pid, Addr vpn)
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

    // zero every fresh frame so no stale data of other processes leaks
    for (Addr i = 0; i < KERNEL_PAGE_SIZE; i += 4)
        K_PMM->store(info.paddr + i, 4, 0);

    std::size_t index = K_PMM->getFrameIndex(info.paddr);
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

    std::size_t victimIndex = static_cast<std::size_t>(found);
    const FrameInfo& info = K_PMM->getFrameTable()[victimIndex];
    Process* process = K_PROC_MANAGER->processList[info.ownerPid];
    auto it = process->getPageTable()->find(info.vpn);
    if (it == process->getPageTable()->end()) PANIC("Victim frame has no page table entry!");
    PTE& pte = it->second;
    Addr paddr = K_PMM->getFrameAddr(victimIndex);

    // the owner must not reach the frame through a stale translation
    this->flushTlbPage(info.ownerPid, info.vpn);

    // read only section or clean page, load from file
    if (!pte.canWrite || (!pte.dirty && !pte.swapped))
    {
        LOG(MMU, INFO, "Evicting CLEAN(CODE) page (Dropping) VPN " + Utils::toHex(info.vpn));
        pte.valid = false;
        pte.swapped = false;
        pte.ppn = 0;
        K_PMM->freeFrame(paddr);
        K_PRP->onFree(victimIndex);
        return;
    }

    // data, stack
    LOG(MMU, INFO, "Evicting DATA page (Swapping) VPN " + Utils::toHex(info.vpn));
    std::vector<Byte> buffer(KERNEL_PAGE_SIZE);

    // load the memory to buffer, and store it in swap
    for (size_t i = 0; i < KERNEL_PAGE_SIZE; ++i)
        buffer[i] = static_cast<Byte>(K_PMM->load(paddr + i, 1));

    int slot = K_SWAP->swapOut(buffer);
    STATS.incSwapOuts();
    if (slot == -1) PANIC("Swap Full!");

    pte.valid = false;
    pte.swapped = true;
    pte.ppn = slot;
    pte.dirty = false;
    K_PMM->freeFrame(paddr);
    K_PRP->onFree(victimIndex);
}

void VirtualMemoryManager::refillTlb(Addr vpn, PTE& pte)
{
    pte.referenced = true;

    Word data = (pte.ppn << 12) | TLB_V;
    if (pte.canRead) data |= TLB_R;
    if (pte.canWrite && pte.dirty) data |= TLB_W;
    if (pte.canExecute) data |= TLB_X;

    CPU_HAL->writeCSR(CSR_MTLBVPN, vpn);
    CPU_HAL->writeCSR(CSR_MTLBDATA, data);
    CPU_HAL->writeCSR(CSR_MTLBCMD, TLB_CMD_WRITE);
}

void VirtualMemoryManager::flushTlbPage(int pid, Addr vpn)
{
    // borrow masid for the owner, then restore the running process
    Word currentAsid = CPU_HAL->readCSR(CSR_MASID);
    CPU_HAL->writeCSR(CSR_MASID, static_cast<Word>(pid));
    CPU_HAL->writeCSR(CSR_MTLBVPN, vpn);
    CPU_HAL->writeCSR(CSR_MTLBCMD, TLB_CMD_FLUSH_PAGE);
    CPU_HAL->writeCSR(CSR_MASID, currentAsid);
}

void VirtualMemoryManager::flushTlbAsid(int pid)
{
    Word currentAsid = CPU_HAL->readCSR(CSR_MASID);
    CPU_HAL->writeCSR(CSR_MASID, static_cast<Word>(pid));
    CPU_HAL->writeCSR(CSR_MTLBCMD, TLB_CMD_FLUSH_ASID);
    CPU_HAL->writeCSR(CSR_MASID, currentAsid);
}
