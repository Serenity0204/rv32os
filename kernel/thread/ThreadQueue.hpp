#pragma once

class Thread;

// FIFO of threads linked through the threads themselves: a thread is in at most one queue
class ThreadQueue
{
public:
    // in front of before, which is in the queue; at the end without one
    void push(Thread* thread, Thread* before = nullptr);
    // nullptr when empty
    Thread* pop();
    void remove(Thread* thread);
    inline Thread* front() const { return this->head; }
    inline bool empty() const { return this->head == nullptr; }

private:
    Thread* head = nullptr;
    Thread* tail = nullptr;
};
