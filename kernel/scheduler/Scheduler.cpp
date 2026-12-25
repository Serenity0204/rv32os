#include "Scheduler.hpp"
#include "Alarm.hpp"
#include "CSRAccess.hpp"
#include "Format.hpp"
#include "HAL.hpp"
#include "Kernel.hpp"
#include "KernelAlias.hpp"
#include "KernelPanic.hpp"
#include "Logger.hpp"
#include "Spinlock.hpp"
#include "Stats.hpp"
#include "SystemConfig.hpp"
#include "Thread.hpp"
#include "Trap.hpp"

// on the console, so that it shows without -logs
static void reportDeadlock()
{
    klib::kprintf("[KERNEL] Deadlock: every thread is blocked, powering off.\n");
    for (Process* process : K_PROC_MANAGER->processList)
    {
        for (Thread* thread : process->getThreads())
        {
            if (thread->getState() != ThreadState::BLOCKED) continue;
            klib::kprintf("[KERNEL]   blocked: PID %d (%s) thread %d\n", process->getPID(), process->getName().c_str(), thread->getTID());
        }
    }
}

Spinlock Scheduler::lock(LOCK_RANK_SCHEDULER);

Scheduler::Scheduler() : policy(new SchedulingPolicyImpl())
{
}

void Scheduler::run()
{
    Scheduler::lock.acquire();
    while (true)
    {
        Thread* next = this->policy->pickNext(this->ready);
        if (next != nullptr)
        {
            this->switchInto(next);
            continue;
        }

        if (!Kernel::hasConsoleWaiters() && !Alarm::hasSleepers() && !DISK_HAL->isBusy() && !K_PROC_MANAGER->hasRunningOnOtherHart())
        {
            if (!K_PROC_MANAGER->hasLiveThread())
            {
                LOG(SCHEDULER, INFO, "All threads terminated.");
                Kernel::shutdown(0);
            }
            // not all terminated, nothing can wake a thread any more
            reportDeadlock();
            Kernel::shutdown(1);
        }
        Kernel::idle();
    }
}

void Scheduler::switchInto(Thread* thread)
{
    STATS.incContextSwitches();
    Process* process = thread->getProcess();
    LOG(SCHEDULER, INFO, "Switching to Thread " + klib::toString(thread->getTID()) + " (PID " + klib::toString(process->getPID()) + ")");

    thread->setState(ThreadState::RUNNING);
    // switch address space on process change: satp = Sv32, ASID = pid (no fence, TLB entries are ASID tagged)
    Word satp = process->getHwPageTable()->getSATP(static_cast<Word>(process->getPID()));
    if (CSRAccess::read<CSR_SATP>() != satp) CSRAccess::write<CSR_SATP>(satp);
    K_PROC_MANAGER->setCurrentThread(thread);
    // a quantum that ran out in a thread that then slept or ended is not the next one's
    if (CSRAccess::read<CSR_MIP>() & MIP_MTIP) Kernel::endQuantum();

    this->chargedUntil[CSRAccess::read<CSR_MHARTID>()] = CLINT_HAL->readTime();
    switchContext(&this->hartContexts[CSRAccess::read<CSR_MHARTID>()], &thread->getContext());
    this->charge(thread);

    // the thread sleeps, yielded or ended: this hart is off its stack
    K_PROC_MANAGER->setCurrentThread(nullptr);
    if (!thread->isKernelStackIntact()) PANIC("Kernel stack overflow");
    if (thread->getState() == ThreadState::TERMINATED) thread->freeKernelStack();
}

void Scheduler::charge(Thread* thread)
{
    uint64_t now = CLINT_HAL->readTime();
    uint64_t& since = this->chargedUntil[CSRAccess::read<CSR_MHARTID>()];
    this->policy->charge(thread, now - since, this->ready);
    since = now;
}

void Scheduler::makeReady(Thread* thread)
{
    // not the uninterruptible waits, one per disk request or busy address space
    if (thread->getState() == ThreadState::BLOCKED && thread->isInterruptible()) LOG(SCHEDULER, INFO, "Thread " + klib::toString(thread->getTID()) + " (PID " + klib::toString(thread->getProcess()->getPID()) + ") woken");
    this->policy->onReady(thread);
    thread->setState(ThreadState::READY);
    // a hart without a thread (an interrupt in idle) takes the first one itself
    bool own = this->ready.empty() && K_PROC_MANAGER->getCurrentThreadOrNull() == nullptr;
    this->ready.push(thread);
    if (!own) Kernel::wakeIdleHarts();
}

void Scheduler::preempt()
{
    SpinGuard guard(Scheduler::lock);
    Thread* self = K_PROC_MANAGER->getCurrentThread();
    // also without anyone waiting: who wakes later starts from here
    this->charge(self);
    if (this->ready.empty() || !this->policy->shouldPreempt(self, this->ready)) return;
    this->makeReady(self);
    this->switchOut();
}

void Scheduler::yield()
{
    SpinGuard guard(Scheduler::lock);
    if (this->ready.empty()) return;
    Thread* self = K_PROC_MANAGER->getCurrentThread();
    this->charge(self);
    this->policy->onYield(self, this->ready);
    this->makeReady(self);
    this->switchOut();
}

void Scheduler::switchOut()
{
    checkSpinlocksHeld(1u << LOCK_RANK_SCHEDULER, "Thread switched out with a spinlock held");
    Thread* self = K_PROC_MANAGER->getCurrentThread();
    if (self->getState() == ThreadState::BLOCKED && self->isInterruptible()) LOG(SCHEDULER, INFO, "Thread " + klib::toString(self->getTID()) + " (PID " + klib::toString(self->getProcess()->getPID()) + ") blocked");
    switchContext(&self->getContext(), &this->hartContexts[CSRAccess::read<CSR_MHARTID>()]);
}
