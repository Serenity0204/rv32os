#include "WaitQueue.hpp"
#include "KernelAlias.hpp"
#include "Process.hpp"
#include "Scheduler.hpp"
#include "Thread.hpp"

bool WaitQueue::sleep(Spinlock& lock, Word* value)
{
    Scheduler::lock.acquire();
    lock.release();
    bool woken = this->sleepScheduled(value);
    lock.acquire();
    return woken;
}

void WaitQueue::sleepUninterruptible(Spinlock& lock)
{
    Thread* self = K_PROC_MANAGER->getCurrentThread();
    Scheduler::lock.acquire();
    self->setInterruptible(false);
    self->setState(ThreadState::BLOCKED);
    this->threads.push(self);
    lock.release();
    K_SCHEDULER->switchOut();
    self->setInterruptible(true);
    Scheduler::lock.release();
    lock.acquire();
}

bool WaitQueue::sleepScheduled(Word* value, Thread* before)
{
    Thread* self = K_PROC_MANAGER->getCurrentThread();
    bool woken = !self->getProcess()->isKilled();
    if (woken && self->hasDeliverableSignal())
    {
        self->setInterrupted(true);
        woken = false;
    }
    if (woken)
    {
        self->setState(ThreadState::BLOCKED);
        this->threads.push(self, before);
        K_SCHEDULER->switchOut();
        // a wake-up by a kill or a signal passes no value
        woken = !self->getProcess()->isKilled() && !self->isInterrupted();
        if (woken && value != nullptr) *value = self->getWakeValue();
    }
    Scheduler::lock.release();
    return woken;
}

void WaitQueue::wakeOne(Word value)
{
    SpinGuard guard(Scheduler::lock);
    Thread* thread = this->threads.front();
    if (thread != nullptr) this->wake(thread, value);
}

void WaitQueue::wake(Thread* thread, Word value)
{
    this->threads.remove(thread);
    thread->setWakeValue(value);
    K_SCHEDULER->makeReady(thread);
}

void WaitQueue::wakeAll(Word value)
{
    SpinGuard guard(Scheduler::lock);
    while (!this->threads.empty()) this->wake(this->threads.front(), value);
}
