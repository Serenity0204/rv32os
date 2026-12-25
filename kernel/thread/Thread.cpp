#include "Thread.hpp"
#include "KernelHeap.hpp"
#include "Trap.hpp"

static const Word KERNEL_STACK_CANARY = 0x57ACCA4E;

Thread::Thread(int id, Process* parent, Addr entry, Addr stack, void* kernelStack) : tcb(new TCB(id, parent, entry, stack))
{
    this->tcb->kernelStack = kernelStack;
    *static_cast<Word*>(kernelStack) = KERNEL_STACK_CANARY;
    Addr top = reinterpret_cast<Addr>(kernelStack) + THREAD_KERNEL_STACK_SIZE;
    this->tcb->frame.kernelSp = top;
    this->tcb->context.sp = top;
    this->tcb->context.ra = reinterpret_cast<Addr>(&threadEntry);
}

Thread::~Thread()
{
    this->freeKernelStack();
    delete this->tcb;
}

bool Thread::isKernelStackIntact() const
{
    return *static_cast<const Word*>(this->tcb->kernelStack) == KERNEL_STACK_CANARY;
}

void Thread::freeKernelStack()
{
    KernelHeap::free(this->tcb->kernelStack);
    this->tcb->kernelStack = nullptr;
}

Word Thread::takePendingSignals()
{
    Word signals = this->tcb->pendingSignals;
    this->tcb->pendingSignals = 0;
    return signals;
}

int Thread::takeSignal()
{
    if (!this->hasDeliverableSignal()) return 0;
    int signum = 1;
    while (!(this->tcb->pendingSignals & (1u << signum))) signum++;
    this->tcb->pendingSignals &= ~(1u << signum);
    return signum;
}

void Thread::enterHandler(int signum, Addr handler, Addr trampoline)
{
    TrapFrame& frame = this->tcb->frame;
    this->tcb->savedFrame = frame;
    this->tcb->inHandler = true;
    frame.pc = handler;
    frame.regs[1] = trampoline;              // ra
    frame.regs[2] &= ~static_cast<Word>(15); // sp
    frame.regs[10] = static_cast<Word>(signum);
}

void Thread::leaveHandler()
{
    Addr kernelSp = this->tcb->frame.kernelSp;
    this->tcb->frame = this->tcb->savedFrame;
    this->tcb->frame.kernelSp = kernelSp;
    this->tcb->inHandler = false;
}

void Thread::copyHandlerState(const Thread& parent)
{
    this->tcb->inHandler = parent.tcb->inHandler;
    this->tcb->savedFrame = parent.tcb->savedFrame;
}
