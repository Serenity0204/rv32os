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
