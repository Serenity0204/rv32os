#include "Mutex.hpp"

Mutex::Mutex() : owner(nullptr), locked(false)
{
}

bool Mutex::acquire(Thread* thread)
{
    if (this->locked)
    {
        thread->setState(ThreadState::BLOCKED);
        this->waitQueue.push(thread);
        return false;
    }

    this->locked = true;
    this->owner = thread;
    return true;
}
bool Mutex::release(Thread* thread)
{
    // a thread that's not the owner trying to release
    if (thread != this->owner) return false;

    // hand the lock to the first waiter that is still blocked (FIFO)
    while (!this->waitQueue.empty())
    {
        Thread* t = this->waitQueue.front();
        this->waitQueue.pop();
        if (t->getState() != ThreadState::BLOCKED) continue;

        // the waiter now owns the lock, finish its lock syscall: a0 = 0 and step over the ecall
        this->owner = t;
        t->getTrapFrame().regs[10] = 0; // a0
        t->setPC(t->getPC() + 4);
        t->setState(ThreadState::READY);
        return true;
    }

    // no waiter, unlock
    this->owner = nullptr;
    this->locked = false;
    return true;
}

bool Mutex::isLocked() const { return this->locked; }