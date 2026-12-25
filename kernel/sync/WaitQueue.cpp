#include "WaitQueue.hpp"
#include "KernelAlias.hpp"
#include "Process.hpp"
#include "Thread.hpp"

bool WaitQueue::sleep(Word* value, Thread* before)
{
    Thread* self = K_PROC_MANAGER->getCurrentThread();
    if (self->getProcess()->isKilled()) return false;
    self->setState(ThreadState::BLOCKED);
    this->threads.push(self, before);
    K_SCHEDULER->switchOut();
    // a wake-up by the kill passes no value
    if (self->getProcess()->isKilled()) return false;
    if (value != nullptr) *value = self->getWakeValue();
    return true;
}

void WaitQueue::sleepUninterruptible()
{
    Thread* self = K_PROC_MANAGER->getCurrentThread();
    self->setInterruptible(false);
    self->setState(ThreadState::BLOCKED);
    this->threads.push(self);
    K_SCHEDULER->switchOut();
    self->setInterruptible(true);
}

void WaitQueue::wakeOne(Word value)
{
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
    while (!this->threads.empty()) this->wakeOne(value);
}
