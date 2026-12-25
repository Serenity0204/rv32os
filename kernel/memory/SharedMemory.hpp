#pragma once
#include "Common.hpp"
#include "Spinlock.hpp"
#include "String.hpp"
#include "Vector.hpp"
#include "WaitQueue.hpp"

class Process;

// named objects of shm_map. slot s lives at SHM_BASE + s * SHM_OBJECT_SIZE in every process that maps it
// its frames are not known to the replacement policy: they are never evicted
class SharedMemory
{
public:
    SharedMemory() = delete;

    // the address, 0 when the size is wrong, a limit is hit or there is no memory
    static Addr map(Process* process, const klib::String& name, Word size);
    static bool unmap(Process* process, Addr addr);
    // a process that ends: its page tables are dropped by the caller, only the objects forget it
    static void detachAll(int pid);
    // the child of a fork maps what its parent maps; the parent's address space lock is held
    static void fork(int parentPid, int childPid);
    static inline bool contains(Addr addr) { return addr >= SHM_BASE && addr < VIRTUAL_MEMORY_SIZE; }

private:
    struct Object
    {
        klib::String name;
        size_t pages;
        // bit p: process p maps it
        Word users;
        // false while its creator still allocates the frames
        bool ready;
        klib::Vector<Addr> frames;
    };

    // protects the table and the users and ready of an object
    static Spinlock lock;
    static Object* objects[SHM_MAX_OBJECTS];
    // who waits for an object that is being created
    static WaitQueue created;

    static inline Addr addressOf(size_t slot) { return SHM_BASE + static_cast<Addr>(slot) * SHM_OBJECT_SIZE; }
    static int find(const klib::String& name);
    // a new object with no frames yet, -1 when there are too many or too much
    static int reserve(const klib::String& name, size_t pages);
    static bool allocate(Process* process, Object& object);
    static void detach(size_t slot, int pid);
    static void destroy(Object* object);
};
