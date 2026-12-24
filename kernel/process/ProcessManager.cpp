#include "ProcessManager.hpp"
#include "CSRAccess.hpp"
#include "Common.hpp"
#include "Format.hpp"
#include "KernelAlias.hpp"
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
    if (process->isKilled()) return;
    process->setKilled(exitCode, end);

    for (Thread* thread : process->getThreads())
    {
        if (thread->getState() != ThreadState::BLOCKED) continue;
        thread->getQueue()->remove(thread);
        K_SCHEDULER->makeReady(thread);
    }
}

void ProcessManager::exitThread(int exitCode)
{
    Thread* self = this->getCurrentThread();
    Process* process = self->getProcess();

    self->setState(ThreadState::TERMINATED);
    self->setExitCode(exitCode);
    process->releaseMutexes(self);

    Thread* joiner = self->getJoinWaiters().front();
    if (joiner != nullptr)
    {
        LOG(SYSCALL, INFO, "Thread " + klib::toString(self->getTID()) + " waking up Joiner " + klib::toString(joiner->getTID()));
        self->getJoinWaiters().wakeAll(static_cast<Word>(exitCode));
    }

    if (!ProcessManager::hasLiveThread(process))
    {
        // the last thread left by itself: its code is the process's
        this->endProcess(process, exitCode, ProcessEnd::Exit);
        this->finishProcess(process);
    }

    // the scheduler loop frees the kernel stack
    K_SCHEDULER->switchOut();
    PANIC("A terminated thread ran again");
}

// no thread of the process runs any more, so no hart translates with its page table in U-mode
void ProcessManager::finishProcess(Process* process)
{
    int pid = process->getPID();
    int exitCode = process->getExitCode();

    process->closeFileHandles();
    process->wipeMemory();
    STATS.recordProcessStats(pid, process->getName(), process->getTotalInstructions());

    this->exitCodes[pid] = exitCode;
    process->getExitWaiters().wakeAll(static_cast<Word>(exitCode));
    // return slot to pool
    process->setActive(false);

    if (process->getEnd() == ProcessEnd::Crash) LOG(KERNEL, INFO, "Killing Process " + klib::toString(pid) + " (CRASHED)");
    else if (process->getEnd() == ProcessEnd::Kill) LOG(KERNEL, INFO, "Killing Process " + klib::toString(pid) + " (KILLED)");
    else LOG(KERNEL, INFO, "Process " + klib::toString(pid) + " (Group Exit) terminated with code " + klib::toString(exitCode));
}

bool ProcessManager::hasLiveThread(Process* process)
{
    for (Thread* thread : process->getThreads())
    {
        if (thread->getState() != ThreadState::TERMINATED) return true;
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
