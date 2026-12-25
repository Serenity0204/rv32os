#include "ProcessManager.hpp"
#include "CSRAccess.hpp"
#include "Common.hpp"
#include "Format.hpp"
#include "KernelAlias.hpp"
#include "KernelPanic.hpp"
#include "Loader.hpp"
#include "Logger.hpp"
#include "Stats.hpp"

Spinlock ProcessManager::lock(LOCK_RANK_PROCESS);

Thread* ProcessManager::getCurrentThread()
{
    Thread* thread = this->getCurrentThreadOrNull();
    if (thread == nullptr) PANIC("No current thread on this hart");
    return thread;
}

Thread* ProcessManager::getCurrentThreadOrNull()
{
    return this->current[CSRAccess::read<CSR_MHARTID>()];
}

void ProcessManager::setCurrentThread(Thread* thread)
{
    this->current[CSRAccess::read<CSR_MHARTID>()] = thread;
}

bool ProcessManager::hasRunningOnOtherHart()
{
    size_t self = CSRAccess::read<CSR_MHARTID>();
    for (size_t h = 0; h < MAX_HARTS; ++h)
    {
        if (h != self && this->current[h] != nullptr && this->current[h]->getState() == ThreadState::RUNNING) return true;
    }
    return false;
}

ProcessManager::ProcessManager()
{
    for (int i = 0; i < MAX_PROCESS; ++i)
    {
        Process* p = new Process(i, "");
        p->setActive(false);
        this->processList.push_back(p);
    }
}

ProcessManager::~ProcessManager()
{
    for (auto* p : this->processList) delete p;
    this->processList.clear();
}

void ProcessManager::endProcess(Process* process, int exitCode, ProcessEnd end)
{
    SpinGuard guard(ProcessManager::lock);
    this->endProcessLocked(process, exitCode, end);
}

void ProcessManager::endProcessLocked(Process* process, int exitCode, ProcessEnd end)
{
    if (process->isKilled()) return;
    {
        // killed is set and the sleepers are taken out in one step, or one could go to sleep in between
        SpinGuard schedulerGuard(Scheduler::lock);
        process->setKilled(exitCode, end);
        for (Thread* thread : process->getThreads())
        {
            if (thread->getState() != ThreadState::BLOCKED || !thread->isInterruptible()) continue;
            thread->getQueue()->remove(thread);
            K_SCHEDULER->makeReady(thread);
        }
    }
    // nor may one that waits for memory go on waiting
    Process::wakeSpaceWaiters();
}

void ProcessManager::exitThread(int exitCode)
{
    Thread* self = this->getCurrentThread();
    Process* process = self->getProcess();

    ProcessManager::lock.acquire();
    self->setExitCode(exitCode);

    Thread* joiner = nullptr;
    {
        // a joiner that has released our lock may still be on its way into the queue
        SpinGuard guard(Scheduler::lock);
        joiner = self->getJoinWaiters().front();
    }
    if (joiner != nullptr)
    {
        LOG(SYSCALL, INFO, "Thread " + klib::toString(self->getTID()) + " waking up Joiner " + klib::toString(joiner->getTID()));
        self->getJoinWaiters().wakeAll(static_cast<Word>(exitCode));
    }

    // the lock is kept from this check to TERMINATED unless we are the last: exactly one thread is
    if (!ProcessManager::hasLiveThread(process, self))
    {
        // the last thread left by itself: its code is the process's
        this->endProcessLocked(process, exitCode, ProcessEnd::Exit);
        ProcessManager::lock.release();
        // still a thread while it cleans up: that may sleep
        this->finishProcess(process);
    }
    // whoever sees TERMINATED and takes the scheduler lock finds this thread off its stack
    Scheduler::lock.acquire();
    self->setState(ThreadState::TERMINATED);
    ProcessManager::lock.release();

    // the scheduler loop frees the kernel stack
    K_SCHEDULER->switchOut();
    PANIC("A terminated thread ran again");
}

// only the current thread of the process is left, in the kernel, so no hart translates with its page table in U-mode
void ProcessManager::finishProcess(Process* process)
{
    int pid = process->getPID();
    int exitCode = process->getExitCode();

    process->closeFileHandles();
    process->wipeMemory();

    // the slot is free and the thread TERMINATED in one step, as claim needs it
    ProcessManager::lock.acquire();
    STATS.recordProcessStats(pid, process->getName(), process->getTotalInstructions());

    this->exitCodes[pid] = exitCode;
    process->getExitWaiters().wakeAll(static_cast<Word>(exitCode));
    // return slot to pool
    process->setActive(false);
    // who found no memory while this process was still on its way out looks again
    Process::wakeSpaceWaiters();

    if (process->getEnd() == ProcessEnd::Crash) LOG(KERNEL, INFO, "Killing Process " + klib::toString(pid) + " (CRASHED)");
    else if (process->getEnd() == ProcessEnd::Kill) LOG(KERNEL, INFO, "Killing Process " + klib::toString(pid) + " (KILLED)");
    else LOG(KERNEL, INFO, "Process " + klib::toString(pid) + " (Group Exit) terminated with code " + klib::toString(exitCode));
}

bool ProcessManager::hasLiveThread(Process* process, const Thread* except)
{
    for (Thread* thread : process->getThreads())
    {
        if (thread != except && thread->getState() != ThreadState::TERMINATED) return true;
    }
    return false;
}

bool ProcessManager::hasLiveThread()
{
    for (Process* process : this->processList)
    {
        if (ProcessManager::hasLiveThread(process)) return true;
    }
    return false;
}

bool ProcessManager::createProcess(const klib::String& filename)
{
    return Loader::loadELF(filename) != -1;
}
