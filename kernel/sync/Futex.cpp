#include "Futex.hpp"
#include "KernelAlias.hpp"
#include "Process.hpp"
#include "Scheduler.hpp"
#include "SharedMemory.hpp"
#include "Thread.hpp"

WaitQueue Futex::queues[Futex::BUCKETS];
Spinlock Futex::lock(LOCK_RANK_FUTEX);

FutexKey Futex::key(const Process* process, Addr addr)
{
    // a shared word has the same address in every process that maps it
    if (SharedMemory::contains(addr)) return {-1, addr};
    // virtual address: it stays the same when the page is swapped out
    return {process->getPID(), addr};
}

WaitQueue& Futex::queueOf(const FutexKey& key)
{
    return Futex::queues[((key.addr >> 2) + static_cast<Addr>(key.space)) % Futex::BUCKETS];
}

bool Futex::wait(const FutexKey& key)
{
    K_PROC_MANAGER->getCurrentThread()->setFutexKey(key);
    return Futex::queueOf(key).sleep(Futex::lock);
}

int Futex::wake(const FutexKey& key, int count)
{
    SpinGuard guard(Futex::lock);
    SpinGuard schedulerGuard(Scheduler::lock);
    WaitQueue& queue = Futex::queueOf(key);
    int woken = 0;
    Thread* next = nullptr;
    for (Thread* thread = queue.front(); thread != nullptr && woken < count; thread = next)
    {
        next = thread->getQueueNext();
        const FutexKey& other = thread->getFutexKey();
        if (other.space != key.space || other.addr != key.addr) continue;
        queue.wake(thread, 0);
        woken++;
    }
    return woken;
}
