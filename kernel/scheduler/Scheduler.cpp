#include "Scheduler.hpp"
#include "CSRAccess.hpp"
#include "Format.hpp"
#include "KernelAlias.hpp"
#include "Logger.hpp"
#include "Stats.hpp"
#include "Thread.hpp"

void Scheduler::preempt()
{
    if (K_PROC_MANAGER->activeThreads.empty())
    {
        return;
    }

    Thread* prev = K_PROC_MANAGER->getCurrentThreadOrNull();
    int nextIndex = -1;
    for (size_t i = 0; i < K_PROC_MANAGER->activeThreads.size(); ++i)
    {
        if (K_PROC_MANAGER->activeThreads[i] == prev)
        {
            nextIndex = static_cast<int>(i);
            break;
        }
    }
    size_t attempts = 0;
    bool found = false;
    size_t count = K_PROC_MANAGER->activeThreads.size();

    do
    {
        nextIndex = (nextIndex + 1) % count;
        attempts++;
        if (K_PROC_MANAGER->activeThreads[nextIndex]->getState() == ThreadState::READY)
        {
            found = true;
            break;
        }
    } while (attempts < count);

    if (!found)
    {
        // No READY thread. Keep running current if it is still runnable
        if (this->checkCurrentThreadRunnable()) return;

        K_PROC_MANAGER->reapTerminatedThreads();
        K_PROC_MANAGER->finishPendingTeardowns();

        if (this->checkAllTerminated())
        {
            LOG(SCHEDULER, INFO, "All threads terminated.");
            return;
        }

        if (K_PROC_MANAGER->hasConsoleWaiters() || K_PROC_MANAGER->hasRunningOnOtherHart()) return;

        // not all dead, nobody waits for input: deadlock
        LOG(SCHEDULER, ERROR, "Deadlock: no READY threads but not all terminated.");
        return;
    }

    // also when nextIndex == prevIndex: a woken console waiter is READY and must become RUNNING again
    {
        Thread* nextThread = K_PROC_MANAGER->activeThreads[nextIndex];
        Process* proc = nextThread->getProcess();
        LOG(SCHEDULER, INFO, "Switching to Thread " + klib::toString(nextThread->getTID()) + " (PID " + klib::toString(proc->getPID()) + ")");
        this->contextSwitch(nextIndex);
    }

    K_PROC_MANAGER->reapTerminatedThreads();
    K_PROC_MANAGER->finishPendingTeardowns();
}

void Scheduler::contextSwitch(size_t nextIndex)
{
    STATS.incContextSwitches();

    Thread* prevThread = K_PROC_MANAGER->getCurrentThreadOrNull();
    Thread* nextThread = K_PROC_MANAGER->activeThreads[nextIndex];

    if (prevThread != nullptr && prevThread->getState() == ThreadState::RUNNING) prevThread->setState(ThreadState::READY);
    nextThread->setState(ThreadState::RUNNING);

    // switch address space on process change: satp = Sv32, ASID = pid (no fence, TLB entries are ASID tagged)
    if (prevThread == nullptr || prevThread->getProcess()->getPID() != nextThread->getProcess()->getPID())
    {
        Process* nextProcess = nextThread->getProcess();
        CSRAccess::write<CSR_SATP>(nextProcess->getHwPageTable()->getSATP(static_cast<Word>(nextProcess->getPID())));
    }

    K_PROC_MANAGER->setCurrentThread(nextThread);
}

bool Scheduler::checkCurrentThreadRunnable()
{
    Thread* current = K_PROC_MANAGER->getCurrentThreadOrNull();
    return current != nullptr && current->getState() == ThreadState::RUNNING;
}

bool Scheduler::checkAllTerminated()
{
    for (auto* t : K_PROC_MANAGER->activeThreads)
    {
        if (t->getState() != ThreadState::TERMINATED) return false;
    }
    return true;
}
