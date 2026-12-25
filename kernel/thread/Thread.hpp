#pragma once

#include "Common.hpp"
#include "Context.hpp"
#include "Futex.hpp"
#include "ThreadQueue.hpp"
#include "TrapFrame.hpp"
#include "WaitQueue.hpp"
#include <cstdint>

class Process;

enum class ThreadState
{
    NEW,
    READY,
    RUNNING,
    BLOCKED,
    TERMINATED
};

class Thread
{
private:
    struct TCB
    {
        bool hasBeenJoined;
        int tid;
        int exitCode;

        ThreadState state;
        TrapFrame frame;
        Process* parent;
        Addr stackTop;

        // where the thread stands inside the kernel, nullptr stack once it is freed
        Context context;
        void* kernelStack;
        // the queue the thread is in, if any
        ThreadQueue* queue;
        Thread* queueNext;
        Word wakeValue;
        // false while it sleeps for something a kill must not cut short
        bool interruptible;
        // set while the thread sleeps in futex_wait
        FutexKey futexKey;
        // RTC time at which sleep_ms ends
        Word wakeTime;
        WaitQueue joinWaiters;
        // weighted time it ran, for the fair scheduling policy
        uint64_t vruntime;

        TCB(int id, Process* p, Addr entryPC, Addr stackPtr) : hasBeenJoined(false),
                                                               tid(id),
                                                               exitCode(0),
                                                               state(ThreadState::NEW),
                                                               frame(),
                                                               parent(p),
                                                               stackTop(stackPtr),
                                                               context(),
                                                               kernelStack(nullptr),
                                                               queue(nullptr),
                                                               queueNext(nullptr),
                                                               wakeValue(0),
                                                               interruptible(true),
                                                               futexKey(),
                                                               wakeTime(0),
                                                               joinWaiters(),
                                                               vruntime(0)
        {
            this->frame.pc = entryPC;
            this->frame.regs[2] = stackPtr; // sp
        }
    };

public:
    // kernelStack: THREAD_KERNEL_STACK_SIZE bytes from the kernel heap, owned by the thread from here on
    Thread(int id, Process* parent, Addr entry, Addr stack, void* kernelStack);

    ~Thread();
    inline int getTID() const { return this->tcb->tid; }
    inline ThreadState getState() const { return this->tcb->state; }
    inline void setState(ThreadState s) { this->tcb->state = s; }

    inline Addr getPC() const { return this->tcb->frame.pc; }
    inline Addr getStackTop() const { return this->tcb->stackTop; }

    inline TrapFrame& getTrapFrame() { return this->tcb->frame; }
    inline Process* getProcess() const { return this->tcb->parent; }

    inline void setHasBeenJoined(bool status) { this->tcb->hasBeenJoined = status; }
    inline bool getHasBeenJoined() const { return this->tcb->hasBeenJoined; }
    inline WaitQueue& getJoinWaiters() { return this->tcb->joinWaiters; }

    inline void setExitCode(int code) { this->tcb->exitCode = code; }
    inline int getExitCode() const { return this->tcb->exitCode; }

    inline Context& getContext() { return this->tcb->context; }
    // false once something ran past the bottom of the kernel stack
    bool isKernelStackIntact() const;
    // not while a hart runs on it
    void freeKernelStack();

    inline ThreadQueue* getQueue() const { return this->tcb->queue; }
    inline void setQueue(ThreadQueue* queue) { this->tcb->queue = queue; }
    inline Thread* getQueueNext() const { return this->tcb->queueNext; }
    inline void setQueueNext(Thread* next) { this->tcb->queueNext = next; }
    inline Word getWakeValue() const { return this->tcb->wakeValue; }
    inline void setWakeValue(Word value) { this->tcb->wakeValue = value; }
    inline bool isInterruptible() const { return this->tcb->interruptible; }
    inline void setInterruptible(bool value) { this->tcb->interruptible = value; }
    inline const FutexKey& getFutexKey() const { return this->tcb->futexKey; }
    inline void setFutexKey(const FutexKey& key) { this->tcb->futexKey = key; }
    inline Word getWakeTime() const { return this->tcb->wakeTime; }
    inline void setWakeTime(Word time) { this->tcb->wakeTime = time; }
    inline uint64_t getVruntime() const { return this->tcb->vruntime; }
    inline void setVruntime(uint64_t value) { this->tcb->vruntime = value; }

private:
    TCB* tcb;
};
