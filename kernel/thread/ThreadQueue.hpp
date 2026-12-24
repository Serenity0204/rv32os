#pragma once

class Thread;

// FIFO of threads linked through the threads themselves: a thread is in at most one queue
class ThreadQueue
{
public:
    void push(Thread* thread);
    // nullptr when empty
    Thread* pop();
    void remove(Thread* thread);
    inline Thread* front() const { return this->head; }
    inline bool empty() const { return this->head == nullptr; }

private:
    Thread* head = nullptr;
    Thread* tail = nullptr;
};
