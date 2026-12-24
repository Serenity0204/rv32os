#include "ProcessManager.hpp"
#include "CSRAccess.hpp"
#include "Common.hpp"
#include "Format.hpp"
#include "KernelPanic.hpp"
#include "Loader.hpp"
#include "Logger.hpp"
#include "Stats.hpp"

Thread* ProcessManager::getCurrentThread()
{
    Thread* thread = this->current[CSRAccess::read<CSR_MHARTID>()];
    if (thread == nullptr) PANIC("No current thread on this hart");
    return thread;
}

void ProcessManager::setCurrentThread(Thread* thread)
{
    this->current[CSRAccess::read<CSR_MHARTID>()] = thread;
}

bool ProcessManager::isCurrentOnOtherHart(Thread* thread)
{
    size_t self = CSRAccess::read<CSR_MHARTID>();
    for (size_t h = 0; h < MAX_HARTS; ++h)
    {
        if (h != self && this->current[h] == thread) return true;
    }
    return false;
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
    if (!process->isActive() || process->isTeardownPending())
    {
        LOG(KERNEL, ERROR, "Killing process with PID: " + klib::toString(pid) + " that is not active.");
        return false;
    }

    // another hart may still run this address space in U-mode: memory, tables and pid wait until it left
    bool deferTeardown = false;
    for (Thread* thread : process->getThreads())
        deferTeardown |= this->isCurrentOnOtherHart(thread);

    if (!deferTeardown) process->wipeMemory();

    // terminate all threads
    for (Thread* thread : process->getThreads())
        this->terminateThread(thread);

    for (Thread* thread : process->getThreads())
        process->releaseMutexes(thread);

    this->exitCodes[pid] = exitCode;

    process->getExitWaiters().wakeAll(static_cast<Word>(exitCode));

    if (deferTeardown)
        process->setTeardownPending(true);
    else
    {
        // record the stats
        STATS.recordProcessStats(pid, process->getName(), process->getTotalInstructions());

        // return slot to pool
        process->setActive(false);
    }

    if (crashed)
    {
        LOG(KERNEL, INFO, "Killing Process " + klib::toString(pid) + " (CRASHED)");
        return true;
    }
    LOG(KERNEL, INFO, "Process " + klib::toString(pid) + " (Group Exit) terminated with code " + klib::toString(exitCode));

    return true;
}

void ProcessManager::terminateThread(Thread* thread)
{
    thread->setState(ThreadState::TERMINATED);
    if (thread->getQueue() != nullptr) thread->getQueue()->remove(thread);

    for (size_t h = 0; h < MAX_HARTS; ++h)
    {
        if (this->current[h] == thread) return;
    }
    thread->freeKernelStack();
}

bool ProcessManager::hasLiveThread()
{
    for (Process* process : this->processList)
    {
        for (Thread* thread : process->getThreads())
        {
            if (thread->getState() != ThreadState::TERMINATED) return true;
        }
    }
    return false;
}

void ProcessManager::finishPendingTeardowns(bool force)
{
    for (Process* process : this->processList)
    {
        if (!process->isTeardownPending()) continue;

        bool running = false;
        for (Thread* thread : process->getThreads())
        {
            for (size_t h = 0; h < MAX_HARTS; ++h)
                running |= this->current[h] == thread;
        }
        if (running && !force) continue;

        process->wipeMemory();
        STATS.recordProcessStats(process->getPID(), process->getName(), process->getTotalInstructions());
        process->setActive(false);
        process->setTeardownPending(false);
    }
}

bool ProcessManager::createProcess(const klib::String& filename)
{
    return Loader::loadELF(filename) != -1;
}
