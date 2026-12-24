#include "WaitQueue.hpp"
#include "KernelAlias.hpp"
#include "Thread.hpp"

Word WaitQueue::sleep()
{
    Thread* self = K_PROC_MANAGER->getCurrentThread();
    self->setState(ThreadState::BLOCKED);
    this->threads.push(self);
    K_SCHEDULER->switchOut();
    return self->getWakeValue();
}

void WaitQueue::wakeOne(Word value)
{
    Thread* thread = this->threads.pop();
    if (thread == nullptr) return;
    thread->setWakeValue(value);
    K_SCHEDULER->makeReady(thread);
}

void WaitQueue::wakeAll(Word value)
{
    while (!this->threads.empty()) this->wakeOne(value);
}
