#include "ProcessManager.hpp"
#include "Common.hpp"
#include "Format.hpp"
#include "Kernel.hpp"
#include "KernelPanic.hpp"
#include "Loader.hpp"
#include "Logger.hpp"
#include "Stats.hpp"

Thread* ProcessManager::getCurrentThread()
{
    if (currentThreadIndex == -1) PANIC("Current thread index is -1");
    if (static_cast<size_t>(currentThreadIndex) >= activeThreads.size()) PANIC("Current thread index out of bound");
    return this->activeThreads[this->currentThreadIndex];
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
    // threads are owned and deleted by their process
    this->activeThreads.clear();

    for (auto* p : this->processList) delete p;
    this->processList.clear();
}

bool ProcessManager::killProcess(int pid)
{
    return this->terminateProcess(pid, -1, true);
}

bool ProcessManager::terminateProcess(int pid, int exitCode, bool crashed)
{
    if (pid < 0 || static_cast<size_t>(pid) >= this->processList.size())
    {
        LOG(KERNEL, ERROR, "Killing process with PID: " + klib::toString(pid) + " that does not exist.");
        return false;
    }

    Process* process = this->processList[pid];
    if (!process->isActive())
    {
        LOG(KERNEL, ERROR, "Killing process with PID: " + klib::toString(pid) + " that is not active.");
        return false;
    }

    // free physical memory and swap slots
    process->wipeMemory();

    // terminate all threads
    for (Thread* thread : process->getThreads())
        thread->setState(ThreadState::TERMINATED);

    // release their locks, every waiter of this process is terminated now so the locks just unlock
    for (Thread* thread : process->getThreads())
        process->releaseMutexes(thread);

    // threads of this process must not stay in other processes' wait lists
    for (auto& entry : this->processWaiters)
    {
        klib::Vector<Thread*>& waiters = entry.second;
        waiters.removeIf([process](Thread* t)
                         { return t->getProcess() == process; });
    }

    // cache exit code for any joiners, kept until this slot is recycled
    this->exitCodes[pid] = exitCode;

    // wake up threads blocked waiting for this process and finish their join_process right here:
    // status through the waiter's page table, a0 = 1, step over the ecall (like a thread join wake-up)
    auto it = this->processWaiters.find(pid);
    if (it != this->processWaiters.end())
    {
        for (Thread* waiter : it->second)
        {
            if (waiter->getState() != ThreadState::BLOCKED) continue;

            Word ret = 1;
            Addr statusAddr = waiter->getJoinStatusAddr();
            if (statusAddr != 0 && !Kernel::storeThreadWord(waiter, statusAddr, static_cast<Word>(exitCode)))
                ret = static_cast<Word>(-1);
            waiter->setJoinStatusAddr(0);
            waiter->getTrapFrame().regs[10] = ret; // a0
            waiter->setPC(waiter->getPC() + 4);
            waiter->setState(ThreadState::READY);
        }
        this->processWaiters.erase(it);
    }

    // record the stats
    STATS.recordProcessStats(pid, process->getName(), process->getTotalInstructions());

    // return slot to pool
    process->setActive(false);

    if (crashed)
    {
        LOG(KERNEL, INFO, "Killing Process " + klib::toString(pid) + " (CRASHED)");
        return true;
    }
    LOG(KERNEL, INFO, "Process " + klib::toString(pid) + " (Group Exit) terminated with code " + klib::toString(exitCode));

    return true;
}

void ProcessManager::removeActiveThread(Thread* thread)
{
    int index = -1;
    for (size_t i = 0; i < this->activeThreads.size(); ++i)
    {
        if (this->activeThreads[i] == thread)
        {
            index = static_cast<int>(i);
            break;
        }
    }
    if (index == -1) return;
    this->activeThreads.erase(this->activeThreads.begin() + index);

    if (index == this->currentThreadIndex) this->currentThreadIndex = -1;
    else if (index < this->currentThreadIndex) this->currentThreadIndex--;
}

void ProcessManager::reapTerminatedThreads()
{
    Thread* current = (this->currentThreadIndex == -1) ? nullptr : this->activeThreads[this->currentThreadIndex];

    size_t removed = this->activeThreads.removeIf([](Thread* t)
                                                  { return t->getState() == ThreadState::TERMINATED; });
    if (removed == 0) return;

    // the current thread may have moved or been removed
    this->currentThreadIndex = -1;
    for (size_t i = 0; i < this->activeThreads.size(); ++i)
    {
        if (this->activeThreads[i] == current)
        {
            this->currentThreadIndex = static_cast<int>(i);
            break;
        }
    }
}

bool ProcessManager::hasConsoleWaiters()
{
    for (Thread* thread : this->activeThreads)
    {
        if (thread->getState() == ThreadState::BLOCKED && thread->isWaitingForConsole()) return true;
    }
    return false;
}

void ProcessManager::wakeConsoleWaiters()
{
    for (Thread* thread : this->activeThreads)
    {
        if (thread->getState() == ThreadState::BLOCKED && thread->isWaitingForConsole())
        {
            thread->setWaitingForConsole(false);
            thread->setState(ThreadState::READY);
        }
    }
}

bool ProcessManager::createProcess(const klib::String& filename)
{
    return Loader::loadELF(filename) != -1;
}
