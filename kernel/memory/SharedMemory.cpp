#include "SharedMemory.hpp"
#include "Format.hpp"
#include "KernelAlias.hpp"
#include "Logger.hpp"
#include "Process.hpp"

Spinlock SharedMemory::lock(LOCK_RANK_LEAF);
SharedMemory::Object* SharedMemory::objects[SHM_MAX_OBJECTS];
WaitQueue SharedMemory::created;

Addr SharedMemory::map(Process* process, const klib::String& name, Word size)
{
    if (size == 0 || size > SHM_OBJECT_SIZE) return 0;
    size_t pages = (size + KERNEL_PAGE_SIZE - 1) / KERNEL_PAGE_SIZE;
    int pid = process->getPID();
    int slot = -1;
    bool isNew = false;
    while (true)
    {
        // held until the pages are mapped, so that no unmap of this process gets in between
        process->lockSpace();
        SharedMemory::lock.acquire();
        slot = SharedMemory::find(name);
        if (slot == -1 || SharedMemory::objects[slot]->ready) break;
        SharedMemory::lock.release();
        process->unlockSpace();
        SpinGuard guard(SharedMemory::lock);
        slot = SharedMemory::find(name);
        if (slot != -1 && !SharedMemory::objects[slot]->ready && !SharedMemory::created.sleep(SharedMemory::lock)) return 0;
    }
    if (slot == -1)
    {
        slot = SharedMemory::reserve(name, pages);
        isNew = slot != -1;
    }
    bool ok = slot != -1 && SharedMemory::objects[slot]->pages == pages;
    if (ok) SharedMemory::objects[slot]->users |= 1u << pid;
    SharedMemory::lock.release();

    // allocating can sleep: the reserved object keeps others of the same name waiting
    if (isNew)
    {
        Object* object = SharedMemory::objects[slot];
        ok = SharedMemory::allocate(process, *object);
        SharedMemory::lock.acquire();
        if (ok) object->ready = true;
        else SharedMemory::objects[slot] = nullptr;
        SharedMemory::lock.release();
        if (!ok) SharedMemory::destroy(object);
        SharedMemory::created.wakeAll(0);
    }

    Addr address = 0;
    if (ok)
    {
        address = SharedMemory::addressOf(slot);
        const Object& object = *SharedMemory::objects[slot];
        for (size_t i = 0; i < object.pages; ++i)
        {
            Addr vpn = address / KERNEL_PAGE_SIZE + i;
            PTE& pte = (*process->getPageTable())[vpn];
            pte.ppn = object.frames[i] / KERNEL_PAGE_SIZE;
            pte.valid = true;
            pte.canRead = true;
            pte.canWrite = true;
            K_VMM->mapPage(process, vpn, pte);
        }
    }
    process->unlockSpace();
    if (address != 0) LOG(SHM, INFO, "PID " + klib::toString(pid) + " mapped shared memory '" + name + "' at " + klib::toHex(address));
    return address;
}

bool SharedMemory::unmap(Process* process, Addr addr)
{
    if (!SharedMemory::contains(addr) || (addr - SHM_BASE) % SHM_OBJECT_SIZE != 0) return false;
    size_t slot = (addr - SHM_BASE) / SHM_OBJECT_SIZE;
    int pid = process->getPID();

    process->lockSpace();
    SharedMemory::lock.acquire();
    Object* object = SharedMemory::objects[slot];
    size_t pages = 0;
    if (object != nullptr && object->ready && (object->users & (1u << pid))) pages = object->pages;
    SharedMemory::lock.release();

    PageTable* pageTable = process->getPageTable();
    for (size_t i = 0; i < pages; ++i)
    {
        auto it = pageTable->find(addr / KERNEL_PAGE_SIZE + i);
        K_VMM->unmapPage(process, it->first, it->second);
        pageTable->erase(it);
    }
    // the frames go only after their translations
    if (pages != 0) SharedMemory::detach(slot, pid);
    process->unlockSpace();
    if (pages != 0) LOG(SHM, INFO, "PID " + klib::toString(pid) + " unmapped shared memory at " + klib::toHex(addr));
    return pages != 0;
}

void SharedMemory::detachAll(int pid)
{
    for (size_t slot = 0; slot < SHM_MAX_OBJECTS; ++slot) SharedMemory::detach(slot, pid);
}

void SharedMemory::fork(int parentPid, int childPid)
{
    SpinGuard guard(SharedMemory::lock);
    for (Object* object : SharedMemory::objects)
    {
        // one still being created has no page in the parent yet
        if (object != nullptr && object->ready && (object->users & (1u << parentPid))) object->users |= 1u << childPid;
    }
}

int SharedMemory::find(const klib::String& name)
{
    for (size_t slot = 0; slot < SHM_MAX_OBJECTS; ++slot)
    {
        if (SharedMemory::objects[slot] != nullptr && SharedMemory::objects[slot]->name == name) return static_cast<int>(slot);
    }
    return -1;
}

int SharedMemory::reserve(const klib::String& name, size_t pages)
{
    size_t total = pages;
    int free = -1;
    for (size_t slot = 0; slot < SHM_MAX_OBJECTS; ++slot)
    {
        if (SharedMemory::objects[slot] != nullptr) total += SharedMemory::objects[slot]->pages;
        else if (free == -1) free = static_cast<int>(slot);
    }
    // a quarter of the frame pool: the rest stays evictable
    if (free == -1 || total > K_PMM->getTotalFrames() / 4) return -1;
    SharedMemory::objects[free] = new Object{name, pages, 0, false, klib::Vector<Addr>()};
    return free;
}

bool SharedMemory::allocate(Process* process, Object& object)
{
    for (size_t i = 0; i < object.pages; ++i)
    {
        Addr frame = 0;
        // 0 may only mean that the space lock was given up for a while: the object is not ready, nobody else touches it
        while (frame == 0)
        {
            frame = K_VMM->takeFrame(process->getPID());
            if (frame == 0 && VirtualMemoryManager::isDying(process)) return false;
        }
        object.frames.push_back(frame);
    }
    return true;
}

void SharedMemory::detach(size_t slot, int pid)
{
    SharedMemory::lock.acquire();
    Object* object = SharedMemory::objects[slot];
    bool last = false;
    if (object != nullptr && (object->users & (1u << pid)))
    {
        object->users &= ~(1u << pid);
        last = object->users == 0;
        if (last) SharedMemory::objects[slot] = nullptr;
    }
    SharedMemory::lock.release();
    if (last) SharedMemory::destroy(object);
}

void SharedMemory::destroy(Object* object)
{
    for (Addr frame : object->frames) K_PMM->freeFrame(frame);
    delete object;
}
