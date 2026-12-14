#pragma once

#include "Common.hpp"
#include "TrapFrame.hpp"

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
        Thread* joiner;
        bool hasBeenJoined;
        int tid;
        int exitCode;

        ThreadState state;
        // registers and pc while the thread is not on the hart
        TrapFrame frame;
        Process* parent;
        Addr stackTop;
        // where join_process stores the exit code when this thread is woken up
        Addr joinStatusAddr;
        // blocked in read(STDIN) until the console has input
        bool waitingForConsole;

        TCB(int id, Process* p, Addr entryPC, Addr stackPtr) : joiner(nullptr),
                                                               hasBeenJoined(false),
                                                               tid(id),
                                                               exitCode(0),
                                                               state(ThreadState::NEW),
                                                               frame(),
                                                               parent(p),
                                                               stackTop(stackPtr),
                                                               joinStatusAddr(0),
                                                               waitingForConsole(false)
        {
            this->frame.pc = entryPC;
            this->frame.regs[2] = stackPtr; // sp
        }
    };

public:
    Thread(int id, Process* parent, Addr entry, Addr stack);

    ~Thread();
    inline int getTid() const { return this->tcb->tid; }
    inline ThreadState getState() const { return this->tcb->state; }
    inline void setState(ThreadState s) { this->tcb->state = s; }

    inline Addr getPC() const { return this->tcb->frame.pc; }
    inline void setPC(Addr pc) { this->tcb->frame.pc = pc; }
    inline Addr getStackTop() const { return this->tcb->stackTop; }

    inline TrapFrame& getTrapFrame() { return this->tcb->frame; }
    inline Process* getProcess() const { return this->tcb->parent; }

    inline Thread* getJoiner() const { return this->tcb->joiner; }
    inline void setJoiner(Thread* t) { this->tcb->joiner = t; }

    inline void setHasBeenJoined(bool status) { this->tcb->hasBeenJoined = status; }
    inline bool getHasBeenJoined() const { return this->tcb->hasBeenJoined; }

    inline void setJoinStatusAddr(Addr addr) { this->tcb->joinStatusAddr = addr; }
    inline Addr getJoinStatusAddr() const { return this->tcb->joinStatusAddr; }

    inline void setWaitingForConsole(bool waiting) { this->tcb->waitingForConsole = waiting; }
    inline bool isWaitingForConsole() const { return this->tcb->waitingForConsole; }

    inline void setExitCode(int code) { this->tcb->exitCode = code; }
    inline int getExitCode() const { return this->tcb->exitCode; }

private:
    TCB* tcb;
};