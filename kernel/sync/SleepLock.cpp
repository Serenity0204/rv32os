#include "SleepLock.hpp"
#include "KernelAlias.hpp"
#include "Scheduler.hpp"
#include "Thread.hpp"

void SleepLock::acquire()
{
    checkSpinlocksHeld(0, "SleepLock acquired with a spinlock held");
    SpinGuard guard(this->inner);
    // release() hands the lock over, so it is ours when we wake
    if (!this->takeIfFree()) this->waiters.sleepUninterruptible(this->inner);
}

bool SleepLock::tryAcquire()
{
    SpinGuard guard(this->inner);
    return this->takeIfFree();
}

bool SleepLock::takeIfFree()
{
    if (this->held) return false;
    this->held = true;
    this->owner = K_PROC_MANAGER->getCurrentThreadOrNull();
    return true;
}

void SleepLock::release()
{
    SpinGuard guard(this->inner);
    SpinGuard schedulerGuard(Scheduler::lock);
    // the oldest waiter gets the lock, nobody can take it in between
    this->owner = this->waiters.front();
    if (this->owner != nullptr) this->waiters.wake(this->owner, 0);
    else this->held = false;
}

bool SleepLock::heldByCurrent() const
{
    // only this thread can make itself the owner or stop being it
    return this->held && this->owner == K_PROC_MANAGER->getCurrentThreadOrNull();
}
