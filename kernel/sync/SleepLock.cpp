#include "SleepLock.hpp"
#include "KernelAlias.hpp"
#include "Spinlock.hpp"
#include "Thread.hpp"

void SleepLock::acquire()
{
    checkNoSpinlockHeld("SleepLock acquired with a spinlock held");
    if (this->tryAcquire()) return;
    // release() hands the lock over, so it is ours when we wake
    this->waiters.sleepUninterruptible();
}

bool SleepLock::tryAcquire()
{
    if (this->held) return false;
    this->held = true;
    this->owner = K_PROC_MANAGER->getCurrentThreadOrNull();
    return true;
}

void SleepLock::release()
{
    // the oldest waiter gets the lock, nobody can take it in between
    this->owner = this->waiters.front();
    if (this->owner != nullptr) this->waiters.wake(this->owner, 0);
    else this->held = false;
}

bool SleepLock::heldByCurrent() const
{
    return this->held && this->owner == K_PROC_MANAGER->getCurrentThreadOrNull();
}
