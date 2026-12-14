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

    int prevIndex = K_PROC_MANAGER->currentThreadIndex;
    int nextIndex = prevIndex;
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

        // drop terminated threads, the current one is not coming back
        K_PROC_MANAGER->reapTerminatedThreads();

        // Check if everyone is terminated -> the kernel shuts down.
        if (this->checkAllTerminated())
        {
            LOG(SCHEDULER, INFO, "All threads terminated.");
            return;
        }

        // threads waiting for console input: the kernel idles until the UART interrupt (Kernel::resumeFrame)
        if (K_PROC_MANAGER->hasConsoleWaiters()) return;

        // No READY and not all dead, nobody waits for input: threads are BLOCKED on join/mutex/process-wait
        // with no one left to wake them -> deadlock.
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

    // switched away, now drop terminated threads from the run list
    K_PROC_MANAGER->reapTerminatedThreads();
}

void Scheduler::contextSwitch(size_t nextIndex)
{
    STATS.incContextSwitches();

    int prevIndex = K_PROC_MANAGER->currentThreadIndex;
    Thread* prevThread = (prevIndex != -1) ? K_PROC_MANAGER->activeThreads[prevIndex] : nullptr;
    Thread* nextThread = K_PROC_MANAGER->activeThreads[nextIndex];

    // Swap RISC-V context: the trap entry saved the registers and pc of the previous thread in its
    // trap frame, the trap return restores the trap frame of whichever thread is current then
    if (prevThread != nullptr && prevThread->getState() == ThreadState::RUNNING) prevThread->setState(ThreadState::READY);
    nextThread->setState(ThreadState::RUNNING);

    // switch address space on process change (or first boot): satp = Sv32, ASID = pid, root of the process page table.
    // no fence: TLB entries are tagged with the ASID
    if (prevThread == nullptr || prevThread->getProcess()->getPID() != nextThread->getProcess()->getPID())
    {
        Process* nextProcess = nextThread->getProcess();
        CSRAccess::write<CSR_SATP>(nextProcess->getHwPageTable()->getSATP(static_cast<Word>(nextProcess->getPID())));
    }

    K_PROC_MANAGER->currentThreadIndex = nextIndex;
}

bool Scheduler::checkCurrentThreadRunnable()
{
    if (K_PROC_MANAGER->currentThreadIndex == -1) return false;
    Thread* current = K_PROC_MANAGER->getCurrentThread();
    if (current->getState() == ThreadState::RUNNING) return true;
    return false;
}

bool Scheduler::checkAllTerminated()
{
    for (auto* t : K_PROC_MANAGER->activeThreads)
    {
        if (t->getState() != ThreadState::TERMINATED) return false;
    }
    return true;
}
