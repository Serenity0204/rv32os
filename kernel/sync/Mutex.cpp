#include "Mutex.hpp"

Mutex::Mutex() : owner(nullptr), locked(false)
{
}

void Mutex::acquire(Thread* thread)
{
    if (this->locked)
    {
        this->waiters.sleep();
        return;
    }

    this->locked = true;
    this->owner = thread;
}
bool Mutex::release(Thread* thread)
{
    // a thread that's not the owner trying to release
    if (thread != this->owner) return false;

    // the first waiter now owns the lock
    if (!this->waiters.empty())
    {
        this->owner = this->waiters.front();
        this->waiters.wakeOne(0);
        return true;
    }

    this->owner = nullptr;
    this->locked = false;
    return true;
}

bool Mutex::isLocked() const { return this->locked; }