#include "SyscallHandler.hpp"
#include "Common.hpp"
#include "Format.hpp"
#include "HAL.hpp"
#include "KernelAlias.hpp"
#include "KernelPanic.hpp"
#include "Loader.hpp"
#include "Logger.hpp"
#include "Stats.hpp"
#include "Utility.hpp"
#include "Vector.hpp"

SyscallResult SyscallHandler::dispatch(const SyscallContext& ctx)
{
    STATS.incSyscalls();

    switch (ctx.id)
    {
    case SyscallID::SYS_EXIT:
        return this->handleExit(ctx);
    case SyscallID::SYS_WRITE:
        return this->handleWrite(ctx);
    case SyscallID::SYS_READ:
        return this->handleRead(ctx);
    case SyscallID::SYS_THREAD_CREATE:
        return this->handleThreadCreate(ctx);
    case SyscallID::SYS_THREAD_EXIT:
        return this->handleThreadExit(ctx);
    case SyscallID::SYS_THREAD_JOIN:
        return this->handleThreadJoin(ctx);
    case SyscallID::SYS_MUTEX_CREATE:
        return this->handleMutexCreate(ctx);
    case SyscallID::SYS_MUTEX_LOCK:
        return this->handleMutexLock(ctx);
    case SyscallID::SYS_MUTEX_UNLOCK:
        return this->handleMutexUnlock(ctx);
    case SyscallID::SYS_OPEN:
        return this->handleOpen(ctx);
    case SyscallID::SYS_CLOSE:
        return this->handleClose(ctx);
    case SyscallID::SYS_CREATE:
        return this->handleCreate(ctx);
    case SyscallID::SYS_SBRK:
        return this->handleSbrk(ctx);
    case SyscallID::SYS_CREATE_PROCESS:
        return this->handleCreateProcess(ctx);
    case SyscallID::SYS_JOIN_PROCESS:
        return this->handleJoinProcess(ctx);
    case SyscallID::SYS_SEEK:
        return this->handleSeek(ctx);
    case SyscallID::SYS_TELL:
        return this->handleTell(ctx);
    case SyscallID::SYS_TIME_MS:
        return this->handleTimeMs(ctx);
    case SyscallID::SYS_FB_INFO:
        return this->handleFbInfo(ctx);
    case SyscallID::SYS_FB_PRESENT:
        return this->handleFbPresent(ctx);
    case SyscallID::SYS_KEY_POLL:
        return this->handleKeyPoll(ctx);
    default:
    {
        LOG(SYSCALL, ERROR, "Unimplemented syscall id: " + klib::toString((int)ctx.id));
        SyscallResult result;
        result.returnValue = (Word)-1;
        return result;
    }
    }
}

SyscallResult SyscallHandler::handleThreadJoin(const SyscallContext& ctx)
{
    // reset status
    SyscallResult result;

    int targetThreadTID = ctx.arg0;
    Thread* current = K_PROC_MANAGER->getCurrentThread();
    Process* process = current->getProcess();

    Thread* targetThread = nullptr;

    // see if the target exist in the first place
    klib::Vector<Thread*>& threads = process->getThreads();
    for (Thread* thread : threads)
    {
        if (thread->getTID() == targetThreadTID)
        {
            targetThread = thread;
            break;
        }
    }

    // no need to reschedule, if the target does not exist in the first place
    if (targetThread == nullptr)
    {
        LOG(SYSCALL, ERROR, "Thread Join Failed: Target Thread ID does not exist " + klib::toString(targetThreadTID));
        result.returnValue = -1;
        return result;
    }

    // cannot join itself
    if (targetThread->getTID() == current->getTID())
    {
        LOG(SYSCALL, ERROR, "Thread Join Failed: Cannot join with yourself");
        result.returnValue = -1;
        return result;
    }

    // has been joined
    if (targetThread->getHasBeenJoined())
    {
        LOG(SYSCALL, ERROR, "Thread Join Failed: Target Thread with ID " + klib::toString(targetThreadTID) + " has been joined by other threads");
        result.returnValue = -1;
        return result;
    }

    // update status
    targetThread->setHasBeenJoined(true);

    // target already dead, return success and continue
    if (targetThread->getState() == ThreadState::TERMINATED)
    {
        result.returnValue = targetThread->getExitCode();
        return result;
    }

    // target still running, block the current thread
    LOG(SYSCALL, INFO, "Thread " + klib::toString(current->getTID()) + " blocking for Thread " + klib::toString(targetThreadTID));

    // set the id and block the current thread
    targetThread->setJoiner(current);
    current->setState(ThreadState::BLOCKED);

    result.advancePC = false;
    result.hasReturnValue = false;
    return result;
}

SyscallResult SyscallHandler::handleThreadExit(const SyscallContext& ctx)
{
    // reset status
    SyscallResult result;

    Word exitCode = ctx.arg0;
    Thread* current = K_PROC_MANAGER->getCurrentThread();

    current->setState(ThreadState::TERMINATED);
    current->setExitCode(exitCode);
    Process* proc = current->getProcess();
    LOG(KERNEL, INFO, "Thread " + klib::toString(current->getTID()) + " (PID " + klib::toString(proc->getPID()) + ")" + " exited code " + klib::toString(exitCode));

    proc->releaseMutexes(current);

    Thread* joiner = current->getJoiner();
    if (joiner != nullptr && joiner->getState() == ThreadState::BLOCKED)
    {
        joiner->setState(ThreadState::READY);
        // pass the exit code to joiner for their ecall
        joiner->getTrapFrame().regs[10] = exitCode; // a0
        // advance joiner PC
        joiner->setPC(joiner->getPC() + 4);
        LOG(SYSCALL, INFO, "Thread " + klib::toString(current->getTID()) + " waking up Joiner " + klib::toString(joiner->getTID()));
    }

    bool lastThread = true;
    for (Thread* thread : proc->getThreads())
    {
        if (thread->getState() != ThreadState::TERMINATED)
        {
            lastThread = false;
            break;
        }
    }
    if (lastThread)
    {
        bool ok = K_PROC_MANAGER->terminateProcess(proc->getPID(), static_cast<int>(exitCode), false);
        if (!ok) PANIC("KERNEL PANIC: Failed to terminate process " + klib::toString(proc->getPID()));
    }

    result.advancePC = false;
    result.hasReturnValue = false;
    return result;
}

SyscallResult SyscallHandler::handleThreadCreate(const SyscallContext& ctx)
{
    // reset status
    SyscallResult result;

    Word entry = ctx.arg0;
    Word arg0 = ctx.arg1;
    Word arg1 = ctx.arg2;

    Thread* current = K_PROC_MANAGER->getCurrentThread();

    Process* proc = current->getProcess();
    Thread* newThread = proc->createThread(entry, arg0, arg1);
    if (newThread == nullptr)
    {
        LOG(SYSCALL, ERROR, "Thread Creation Failed");
        // Return -1 to user
        result.returnValue = -1;
        return result;
    }
    newThread->setState(ThreadState::READY);
    K_PROC_MANAGER->activeThreads.push_back(newThread);

    LOG(SYSCALL, INFO, "Created Thread " + klib::toString(newThread->getTID()) + " (PID " + klib::toString(proc->getPID()) + ")");

    result.returnValue = newThread->getTID();
    return result;
}

SyscallResult SyscallHandler::handleWrite(const SyscallContext& ctx)
{
    // reset status
    SyscallResult result;

    Process* current = K_PROC_MANAGER->getCurrentThread()->getProcess();
    LOG(SYSCALL, DEBUG, "Write called by PID " + klib::toString(current->getPID()));

    Word rawFD = ctx.arg0;
    Word addr = ctx.arg1;
    Word count = ctx.arg2;

    // get file handle
    int fd = static_cast<int>(rawFD);
    FileHandleInterface* handle = current->getFileHandle(fd);
    // if not valid
    if (handle == nullptr)
    {
        result.returnValue = -1;
        return result;
    }

    klib::Vector<Byte> buffer;
    Word total = 0;
    while (total < count)
    {
        size_t chunk = klib::min(static_cast<size_t>(count - total), static_cast<size_t>(KERNEL_PAGE_SIZE));
        if (!Kernel::copyFromGuest(addr + total, buffer, chunk))
        {
            result.returnValue = static_cast<Word>(-1);
            return result;
        }

        // synchronous: IO completes instantly, never blocks
        int written = handle->write(buffer, chunk);
        if (written < 0)
        {
            if (total == 0)
            {
                result.returnValue = static_cast<Word>(-1);
                return result;
            }
            break;
        }
        total += static_cast<Word>(written);
        if (static_cast<size_t>(written) < chunk) break;
    }
    result.returnValue = total;

    return result;
}

SyscallResult SyscallHandler::handleRead(const SyscallContext& ctx)
{
    // reset status
    SyscallResult result;

    Process* current = K_PROC_MANAGER->getCurrentThread()->getProcess();

    LOG(SYSCALL, DEBUG, "Read called by PID " + klib::toString(current->getPID()));

    Word rawFD = ctx.arg0;
    Word addr = ctx.arg1;
    Word count = ctx.arg2;

    // get file handle
    int fd = static_cast<int>(rawFD);
    FileHandleInterface* handle = current->getFileHandle(fd);
    // if not valid
    if (handle == nullptr)
    {
        result.returnValue = -1;
        return result;
    }

    // nothing buffered on the console yet: the thread sleeps until the UART interrupt, then this ecall runs again
    if (count > 0 && handle->wouldBlock())
    {
        LOG(SYSCALL, DEBUG, "Read: PID " + klib::toString(current->getPID()) + " waits for console input");
        Kernel::waitForConsole(K_PROC_MANAGER->getCurrentThread());
        result.advancePC = false;
        result.hasReturnValue = false;
        return result;
    }

    klib::Vector<Byte> buffer;
    Word total = 0;
    while (total < count)
    {
        size_t chunk = klib::min(static_cast<size_t>(count - total), static_cast<size_t>(KERNEL_PAGE_SIZE));
        buffer.resize(chunk);
        int bytesRead = handle->read(buffer, chunk);
        if (bytesRead <= 0)
        {
            if (total == 0)
            {
                result.returnValue = static_cast<Word>(bytesRead);
                return result;
            }
            break;
        }

        // Copy back to User VM (fault-aware: fresh heap pages fault here)
        buffer.resize(static_cast<size_t>(bytesRead));
        if (!Kernel::copyToGuest(addr + total, buffer))
        {
            result.returnValue = static_cast<Word>(-1);
            return result;
        }
        total += static_cast<Word>(bytesRead);

        if (static_cast<size_t>(bytesRead) < chunk) break;
    }
    result.returnValue = total;

    return result;
}

SyscallResult SyscallHandler::handleOpen(const SyscallContext& ctx)
{
    SyscallResult result;

    Word pathAddr = ctx.arg0;
    klib::String filename;
    if (!Kernel::readGuestString(pathAddr, filename, MAX_FILE_NAME_LENGTH))
    {
        result.returnValue = static_cast<Word>(-1);
        return result;
    }

    FileHandleInterface* handle = K_VFS->open(filename);
    if (handle == nullptr)
    {
        result.returnValue = -1;
        return result;
    }

    // file exists
    Process* current = K_PROC_MANAGER->getCurrentThread()->getProcess();
    int fd = current->addFileHandle(handle);
    LOG(SYSCALL, INFO, "Opened file: " + filename + " (FD " + klib::toString(fd) + ")");

    if (fd == -1)
    {
        handle->close();
        delete handle;
        result.returnValue = -1;
        return result;
    }

    result.returnValue = fd;

    return result;
}

SyscallResult SyscallHandler::handleClose(const SyscallContext& ctx)
{
    SyscallResult result;
    Word fd = ctx.arg0;

    Process* current = K_PROC_MANAGER->getCurrentThread()->getProcess();
    bool ok = current->closeFileHandle(fd);
    int code = ok ? 0 : -1;
    result.returnValue = code;
    return result;
}

SyscallResult SyscallHandler::handleSeek(const SyscallContext& ctx)
{
    SyscallResult result;

    int fd = static_cast<int>(ctx.arg0);
    int offset = static_cast<int>(ctx.arg1);
    int whence = static_cast<int>(ctx.arg2);

    Process* current = K_PROC_MANAGER->getCurrentThread()->getProcess();
    FileHandleInterface* handle = current->getFileHandle(fd);
    if (handle == nullptr || (whence != 0 && whence != 1 && whence != 2))
    {
        result.returnValue = static_cast<Word>(-1);
        return result;
    }

    result.returnValue = static_cast<Word>(handle->seekTo(offset, whence));
    return result;
}

SyscallResult SyscallHandler::handleTell(const SyscallContext& ctx)
{
    SyscallResult result;

    int fd = static_cast<int>(ctx.arg0);

    Process* current = K_PROC_MANAGER->getCurrentThread()->getProcess();
    FileHandleInterface* handle = current->getFileHandle(fd);
    if (handle == nullptr)
    {
        result.returnValue = static_cast<Word>(-1);
        return result;
    }

    result.returnValue = static_cast<Word>(handle->tell());
    return result;
}

SyscallResult SyscallHandler::handleTimeMs(const SyscallContext&)
{
    SyscallResult result;

    result.returnValue = RTC_HAL->nowMs();
    return result;
}

SyscallResult SyscallHandler::handleFbInfo(const SyscallContext& ctx)
{
    SyscallResult result;

    Word addr = ctx.arg0;
    if (!Kernel::storeGuestWord(addr, FB_HAL->width()) || !Kernel::storeGuestWord(addr + 4, FB_HAL->height()))
    {
        result.returnValue = static_cast<Word>(-1);
        return result;
    }

    result.returnValue = 0;
    return result;
}

SyscallResult SyscallHandler::handleFbPresent(const SyscallContext& ctx)
{
    SyscallResult result;

    Word addr = ctx.arg0;
    Word length = ctx.arg1;
    if (length > FB_HAL->width() * FB_HAL->height() * 4)
    {
        result.returnValue = static_cast<Word>(-1);
        return result;
    }

    // each page is translated (faulted or swapped in) and copied at once, before another page can evict its frame
    Word done = 0;
    while (done < length)
    {
        Addr vaddr = addr + done;
        Word chunk = klib::min(length - done, static_cast<Word>(KERNEL_PAGE_SIZE - (vaddr & 0xFFF)));
        Addr paddr = 0;
        if (!Kernel::translateCurrentRead(vaddr, paddr))
        {
            result.returnValue = static_cast<Word>(-1);
            return result;
        }
        FB_HAL->copyFromPhys(done, paddr, chunk);
        done += chunk;
    }

    FB_HAL->present();
    result.returnValue = 0;
    return result;
}

SyscallResult SyscallHandler::handleKeyPoll(const SyscallContext&)
{
    SyscallResult result;

    result.returnValue = static_cast<Word>(KBD_HAL->poll());
    return result;
}

SyscallResult SyscallHandler::handleCreate(const SyscallContext& ctx)
{
    SyscallResult result;

    Word pathAddr = ctx.arg0;
    Word size = ctx.arg1;
    klib::String filename;
    if (!Kernel::readGuestString(pathAddr, filename, MAX_FILE_NAME_LENGTH))
    {
        result.returnValue = static_cast<Word>(-1);
        return result;
    }

    bool success = K_VFS->createFile(filename, size);
    if (!success)
    {
        LOG(SYSCALL, ERROR, "Failed to create file: " + filename);
        result.returnValue = -1;
        return result;
    }

    LOG(SYSCALL, INFO, "Created file: " + filename + " (Size: " + klib::toString(size) + ")");
    result.returnValue = 0;

    return result;
}

SyscallResult SyscallHandler::handleSbrk(const SyscallContext& ctx)
{
    // reset status
    SyscallResult result;

    int increment = static_cast<int>(ctx.arg0);
    Process* current = K_PROC_MANAGER->getCurrentThread()->getProcess();
    Addr oldBreak = current->sbrk(increment);

    // sbrk failed
    if (oldBreak == 0)
    {
        LOG(SYSCALL, ERROR, "Sbrk failed: Out of Heap Memory");
        result.returnValue = -1;
        return result;
    }

    LOG(SYSCALL, DEBUG, "Sbrk successful. New Break: " + klib::toHex(current->getProgramBreak()));
    result.returnValue = oldBreak;
    return result;
}

SyscallResult SyscallHandler::handleMutexCreate(const SyscallContext&)
{
    // reset status
    SyscallResult result;

    Thread* current = K_PROC_MANAGER->getCurrentThread();
    int mutexID = current->getProcess()->createMutex();
    result.returnValue = mutexID;
    return result;
}

SyscallResult SyscallHandler::handleMutexLock(const SyscallContext& ctx)
{
    // reset status
    SyscallResult result;

    int mutexID = ctx.arg0;
    Thread* current = K_PROC_MANAGER->getCurrentThread();
    Process* process = current->getProcess();
    Mutex* lock = process->getMutex(mutexID);

    // not valid lock, error
    if (lock == nullptr)
    {
        result.error = true;
        result.returnValue = -1;
        return result;
    }

    bool acquired = lock->acquire(current);

    // if lock is held, block without advancing PC, the releaser hands the lock over and advances it
    if (!acquired)
    {
        result.advancePC = false;
        result.hasReturnValue = false;
        return result;
    }

    // lock is acquired, just advance PC and return 0
    result.returnValue = 0;
    return result;
}
SyscallResult SyscallHandler::handleMutexUnlock(const SyscallContext& ctx)
{
    // reset status
    SyscallResult result;

    int mutexID = ctx.arg0;
    Thread* current = K_PROC_MANAGER->getCurrentThread();
    Process* process = current->getProcess();
    Mutex* lock = process->getMutex(mutexID);

    // not valid lock
    if (lock == nullptr)
    {
        result.error = true;
        result.returnValue = -1;
        return result;
    }

    // try to release
    bool success = lock->release(current);

    // not the owner releasing the lock
    if (!success)
    {
        result.error = true;
        result.returnValue = -1;
        return result;
    }

    // releasing success
    result.returnValue = 0;
    return result;
}

SyscallResult SyscallHandler::handleCreateProcess(const SyscallContext& ctx)
{
    SyscallResult result;

    // read virtual memory string for filename
    Word pathAddr = ctx.arg0;
    klib::String filename;
    if (!Kernel::readGuestString(pathAddr, filename, MAX_FILE_NAME_LENGTH))
    {
        result.returnValue = static_cast<Word>(-1);
        return result;
    }

    int createdPID = Loader::loadELF(filename);
    if (createdPID == -1)
    {
        LOG(SYSCALL, ERROR, "Create process failed for file: " + filename);
        result.returnValue = -1;
        return result;
    }
    result.returnValue = createdPID;
    return result;
}

SyscallResult SyscallHandler::handleJoinProcess(const SyscallContext& ctx)
{
    SyscallResult result;

    int targetPID = static_cast<int>(ctx.arg0);
    Word statusPtr = ctx.arg1;
    Thread* current = K_PROC_MANAGER->getCurrentThread();

    if (targetPID == current->getProcess()->getPID())
    {
        LOG(SYSCALL, ERROR, "Join failed: process cannot join itself " + klib::toString(targetPID));
        result.returnValue = static_cast<Word>(-1);
        return result;
    }

    if (K_PROC_MANAGER->exitCodes.count(targetPID))
    {
        int exitCode = K_PROC_MANAGER->exitCodes[targetPID];
        if (statusPtr != 0 && !Kernel::storeGuestWord(statusPtr, static_cast<Word>(exitCode)))
        {
            result.returnValue = static_cast<Word>(-1);
            return result;
        }

        result.returnValue = 1;
        LOG(SYSCALL, INFO, "Join instantly reaped cached Exit Code for PID " + klib::toString(targetPID));
        return result;
    }

    bool validPID = (targetPID >= 0) && (targetPID < MAX_PROCESS) && K_PROC_MANAGER->processList[targetPID]->isActive();

    // invalid PID
    if (!validPID)
    {
        LOG(SYSCALL, ERROR, "Join failed: invalid or inactive PID " + klib::toString(targetPID));
        result.returnValue = -1;
        return result;
    }

    // if process still running
    K_PROC_MANAGER->processWaiters[targetPID].push_back(current);
    current->setJoinStatusAddr(statusPtr);
    current->setState(ThreadState::BLOCKED);

    result.advancePC = false;
    result.hasReturnValue = false;

    LOG(SYSCALL, INFO, "Thread " + klib::toString(current->getTID()) + " BLOCKED waiting for PID " + klib::toString(targetPID));
    // PC is NOT advanced: the exiting process finishes this syscall for us (status, a0 = 1, pc + 4),
    // so a recycled PID can never be joined by mistake. an unwritable status pointer then returns -1
    return result;
}

SyscallResult SyscallHandler::handleExit(const SyscallContext& ctx)
{
    // reset status
    SyscallResult result;

    Word exitCode = ctx.arg0;
    Thread* current = K_PROC_MANAGER->getCurrentThread();

    Process* proc = current->getProcess();
    int currentPID = proc->getPID();

    bool ok = K_PROC_MANAGER->terminateProcess(currentPID, static_cast<int>(exitCode), false);
    if (!ok) PANIC("KERNEL PANIC: Failed to terminate process " + klib::toString(currentPID));

    result.advancePC = false;
    result.hasReturnValue = false;
    return result;
}