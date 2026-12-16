#include "ProcessManager.hpp"
#include "CSRAccess.hpp"
#include "Common.hpp"
#include "Format.hpp"
#include "Kernel.hpp"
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

Thread* ProcessManager::getCurrentThreadOrNull()
{
    return this->current[CSRAccess::read<CSR_MHARTID>()];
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
        thread->setState(ThreadState::TERMINATED);

    for (Thread* thread : process->getThreads())
        process->releaseMutexes(thread);

    for (auto& entry : this->processWaiters)
    {
        klib::Vector<Thread*>& waiters = entry.second;
        waiters.removeIf([process](Thread* t)
                         { return t->getProcess() == process; });
    }

    this->exitCodes[pid] = exitCode;

    // wake join_process waiters and finish their syscall here: status via the waiter's page table, a0 = 1, pc += 4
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

    for (size_t h = 0; h < MAX_HARTS; ++h)
    {
        if (this->current[h] == thread) this->current[h] = nullptr;
    }
}

void ProcessManager::reapTerminatedThreads()
{
    Thread* self = this->getCurrentThreadOrNull();

    size_t removed = this->activeThreads.removeIf([this](Thread* t)
                                                  { return t->getState() == ThreadState::TERMINATED && !this->isCurrentOnOtherHart(t); });
    if (removed == 0) return;

    if (self != nullptr && self->getState() == ThreadState::TERMINATED) this->setCurrentThread(nullptr);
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
