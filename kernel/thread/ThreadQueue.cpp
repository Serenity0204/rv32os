#include "ThreadQueue.hpp"
#include "Thread.hpp"

void ThreadQueue::push(Thread* thread, Thread* before)
{
    Thread* prev = this->tail;
    if (before != nullptr)
    {
        prev = nullptr;
        for (Thread* current = this->head; current != before; current = current->getQueueNext()) prev = current;
    }
    thread->setQueue(this);
    thread->setQueueNext(before);
    if (prev != nullptr) prev->setQueueNext(thread);
    else this->head = thread;
    if (before == nullptr) this->tail = thread;
}

Thread* ThreadQueue::pop()
{
    Thread* thread = this->head;
    if (thread != nullptr) this->remove(thread);
    return thread;
}

void ThreadQueue::remove(Thread* thread)
{
    Thread* prev = nullptr;
    Thread* current = this->head;
    while (current != nullptr && current != thread)
    {
        prev = current;
        current = current->getQueueNext();
    }
    if (current == nullptr) return;

    if (prev != nullptr) prev->setQueueNext(thread->getQueueNext());
    else this->head = thread->getQueueNext();
    if (this->tail == thread) this->tail = prev;
    thread->setQueue(nullptr);
    thread->setQueueNext(nullptr);
}
