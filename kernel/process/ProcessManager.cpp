#include "ProcessManager.hpp"
#include "BuddyAllocator.hpp"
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

// whether the kernel has the memory to copy a page table of that many entries: running out in new is fatal
static bool hasRoomForPageTable(size_t entries)
{
    // pages that stay free for the rest of the child
    const size_t MARGIN = 64;
    // the map doubles from 16 and is at most 3/4 full
    size_t capacity = 16;
    while (entries * 4 > capacity * 3) capacity *= 2;
    size_t slots = capacity * sizeof(PageTable::Entry);
    size_t order = 0;
    while ((KERNEL_PAGE_SIZE << order) < slots) order++;

    size_t free = BuddyAllocator::freePages(BuddyAllocator::Zone::Kernel) + BuddyAllocator::freePages(BuddyAllocator::Zone::User);
    // twice the block: the smaller table stays until the larger one is filled
    return free >= (2u << order) + MARGIN && BuddyAllocator::hasBlock(order);
}

int ProcessManager::claimSlot(int firstSlot, const klib::String& name)
{
    SpinGuard guard(ProcessManager::lock);
    for (int pid = firstSlot; pid < static_cast<int>(this->processList.size()); ++pid)
    {
        Process* process = this->processList[pid];
        // slot holds a non active process
        if (process->isActive()) continue;
        // a join of the new process must not see the old code
        this->exitCodes.erase(pid);
        process->claim(name);
        return pid;
    }
    return -1;
}

int ProcessManager::fork()
{
    Thread* self = this->getCurrentThread();
    Process* parent = self->getProcess();
    if (self->getTID() != 0) return -1;

    // never slot 0: fork returns 0 in the child
    int pid = this->claimSlot(1, parent->getName());
    if (pid == -1) return -1;
    Process* child = this->processList[pid];

    FileHandleInterface* executable = parent->getExecutable();
    executable->retain();
    child->recycle(executable);
    child->copyFileHandles(parent);
    {
        SpinGuard guard(ProcessManager::lock);
        child->setNice(parent->getNice());
    }

    // no eviction touches a frame while it gets its second owner: it would need the parent's lock
    parent->lockSpace();
    child->lockSpace();
    bool room = hasRoomForPageTable(parent->getPageTable()->size());
    if (room) child->copyMemory(parent);
    child->unlockSpace();
    parent->unlockSpace();

    // fails without kernel memory for its stack
    Thread* thread = room ? child->createThread(self->getPC(), 0, 0) : nullptr;
    if (thread == nullptr)
    {
        child->closeFileHandles();
        child->discard();
        return -1;
    }

    TrapFrame& frame = thread->getTrapFrame();
    Addr kernelSp = frame.kernelSp;
    frame = self->getTrapFrame();
    frame.kernelSp = kernelSp;
    // fork returns 0, after the ecall (which handleSyscall steps over for the parent)
    frame.regs[10] = 0;
    frame.pc += 4;
    thread->copyHandlerState(*self);
    {
        // only now: a signal for a handler needs a thread
        SpinGuard guard(ProcessManager::lock);
        child->copySignalHandlers(parent);
    }
    {
        SpinGuard guard(Scheduler::lock);
        K_SCHEDULER->makeReady(thread);
    }

    LOG(PROCESS, INFO, "Process " + klib::toString(parent->getPID()) + " forked Process " + klib::toString(pid));
    return pid;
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

void ProcessManager::sendSignal(Process* process, int signum)
{
    Addr handler = process->getSignalHandler(signum);
    if (handler == SIGNAL_IGNORE) return;
    // SIGKILL never has another disposition
    if (handler == SIGNAL_DEFAULT) this->endBySignal(process, signum);
    else ProcessManager::postSignals(process, 1u << signum);
}

void ProcessManager::endBySignal(Process* process, int signum)
{
    // SIGKILL says it itself; and another line would make kill outlast a quantum
    if (signum != SIGNAL_KILL) LOG(SIGNAL, INFO, "Signal " + klib::toString(signum) + " ends Process " + klib::toString(process->getPID()) + " (default action)");
    this->endProcessLocked(process, 128 + signum, ProcessEnd::Kill);
}

void ProcessManager::postSignals(Process* process, Word signals, const Thread* except)
{
    SpinGuard guard(Scheduler::lock);
    for (Thread* thread : process->getThreads())
    {
        if (thread == except || thread->getState() == ThreadState::TERMINATED) continue;
        thread->addPendingSignals(signals);
        if (thread->getState() == ThreadState::BLOCKED && thread->isInterruptible() && !thread->isInHandler())
        {
            thread->getQueue()->remove(thread);
            thread->setInterrupted(true);
            K_SCHEDULER->makeReady(thread);
        }
        return;
    }
}

void ProcessManager::deliverSignal()
{
    Thread* self = this->getCurrentThread();
    {
        // one posted just after this look waits for the next trap
        SpinGuard guard(Scheduler::lock);
        if (!self->hasDeliverableSignal()) return;
    }

    Process* process = self->getProcess();
    SpinGuard guard(ProcessManager::lock);
    while (true)
    {
        int signum = 0;
        {
            SpinGuard schedulerGuard(Scheduler::lock);
            signum = self->takeSignal();
        }
        if (signum == 0) return;

        // may have changed since the signal was sent
        Addr handler = process->getSignalHandler(signum);
        if (handler == SIGNAL_IGNORE) continue;
        if (handler == SIGNAL_DEFAULT) this->endBySignal(process, signum);
        else
        {
            self->enterHandler(signum, handler, process->getSignalTrampoline());
            LOG(SIGNAL, INFO, "Thread " + klib::toString(self->getTID()) + " (PID " + klib::toString(process->getPID()) + ") enters its handler for signal " + klib::toString(signum));
        }
        return;
    }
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
        self->getJoinWaiters().wakeAll(static_cast<Word>(exitCode));
        self->setHasBeenJoined(true);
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
    // pending signals go to a thread that goes on
    Word pending = 0;
    {
        SpinGuard guard(Scheduler::lock);
        pending = self->takePendingSignals();
    }
    if (pending != 0) ProcessManager::postSignals(process, pending, self);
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

    if (process->getEnd() == ProcessEnd::Crash) LOG(PROCESS, INFO, "Killing Process " + klib::toString(pid) + " (CRASHED)");
    else if (process->getEnd() == ProcessEnd::Kill) LOG(PROCESS, INFO, "Killing Process " + klib::toString(pid) + " (KILLED)");
    else LOG(PROCESS, INFO, "Process " + klib::toString(pid) + " (Group Exit) terminated with code " + klib::toString(exitCode));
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

bool ProcessManager::isOnlyMainThread()
{
    Thread* self = this->getCurrentThread();
    SpinGuard guard(ProcessManager::lock);
    return self->getTID() == 0 && !ProcessManager::hasLiveThread(self->getProcess(), self);
}

bool ProcessManager::createProcess(const klib::String& filename)
{
    return Loader::loadELF(filename) != -1;
}
