#include "SyscallHandler.hpp"
#include "Alarm.hpp"
#include "Common.hpp"
#include "Format.hpp"
#include "Futex.hpp"
#include "HAL.hpp"
#include "KernelAlias.hpp"
#include "KernelPanic.hpp"
#include "Loader.hpp"
#include "Logger.hpp"
#include "PhysMem.hpp"
#include "Pipe.hpp"
#include "SharedMemory.hpp"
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
    case SyscallID::SYS_NICE:
        return this->handleNice(ctx);
    case SyscallID::SYS_FB_INFO:
        return this->handleFbInfo(ctx);
    case SyscallID::SYS_FB_PRESENT:
        return this->handleFbPresent(ctx);
    case SyscallID::SYS_KEY_POLL:
        return this->handleKeyPoll(ctx);
    case SyscallID::SYS_KILL:
        return this->handleKill(ctx);
    case SyscallID::SYS_SIGNAL:
        return this->handleSignal(ctx);
    case SyscallID::SYS_SIGRETURN:
        return this->handleSigreturn(ctx);
    case SyscallID::SYS_FUTEX_WAIT:
        return this->handleFutexWait(ctx);
    case SyscallID::SYS_FUTEX_WAKE:
        return this->handleFutexWake(ctx);
    case SyscallID::SYS_SLEEP:
        return this->handleSleep(ctx);
    case SyscallID::SYS_YIELD:
        return this->handleYield(ctx);
    case SyscallID::SYS_PIPE:
        return this->handlePipe(ctx);
    case SyscallID::SYS_CREATE_PROCESS_IO:
        return this->handleCreateProcessIO(ctx);
    case SyscallID::SYS_SHM_MAP:
        return this->handleShmMap(ctx);
    case SyscallID::SYS_SHM_UNMAP:
        return this->handleShmUnmap(ctx);
    case SyscallID::SYS_MMAP:
        return this->handleMmap(ctx);
    case SyscallID::SYS_MUNMAP:
        return this->handleMunmap(ctx);
    case SyscallID::SYS_FORK:
        return this->handleFork(ctx);
    case SyscallID::SYS_GETPID:
        return this->handleGetPID(ctx);
    case SyscallID::SYS_EXEC:
        return this->handleExec(ctx);
    case SyscallID::SYS_DUP2:
        return this->handleDup2(ctx);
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
    SpinGuard guard(ProcessManager::lock);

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

    // being joined: its exit code is taken, or someone sleeps for it
    bool joined = targetThread->getHasBeenJoined();
    {
        SpinGuard schedulerGuard(Scheduler::lock);
        joined = joined || !targetThread->getJoinWaiters().empty();
    }
    if (joined)
    {
        LOG(SYSCALL, ERROR, "Thread Join Failed: Target Thread with ID " + klib::toString(targetThreadTID) + " has been joined by other threads");
        result.returnValue = -1;
        return result;
    }

    // target already dead, return success and continue
    if (targetThread->getState() == ThreadState::TERMINATED)
    {
        targetThread->setHasBeenJoined(true);
        result.returnValue = targetThread->getExitCode();
        return result;
    }

    // target still running, block the current thread
    LOG(SYSCALL, INFO, "Thread " + klib::toString(current->getTID()) + " (PID " + klib::toString(process->getPID()) + ") waits for Thread " + klib::toString(targetThreadTID));

    // the target wakes us with its exit code
    Word exitCode = 0;
    if (targetThread->getJoinWaiters().sleep(ProcessManager::lock, &exitCode)) result.returnValue = exitCode;
    return result;
}

SyscallResult SyscallHandler::handleThreadExit(const SyscallContext& ctx)
{
    Word exitCode = ctx.arg0;
    Thread* current = K_PROC_MANAGER->getCurrentThread();
    LOG(KERNEL, INFO, "Thread " + klib::toString(current->getTID()) + " (PID " + klib::toString(current->getProcess()->getPID()) + ")" + " exited code " + klib::toString(exitCode));

    K_PROC_MANAGER->exitThread(static_cast<int>(exitCode));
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
    // read before it can run, end and have its slot reused
    int tid = newThread->getTID();
    {
        SpinGuard guard(Scheduler::lock);
        K_SCHEDULER->makeReady(newThread);
    }

    LOG(SYSCALL, INFO, "Created Thread " + klib::toString(tid) + " (PID " + klib::toString(proc->getPID()) + ")");

    result.returnValue = tid;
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
    FileRef ref(current->getFileHandle(fd));
    FileHandleInterface* handle = ref.get();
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

        // may sleep: for the disk, or for room in a pipe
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
    // a signal after the first piece: the short count, not the whole write again
    if (total > 0) K_PROC_MANAGER->getCurrentThread()->setInterrupted(false);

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
    FileRef ref(current->getFileHandle(fd));
    FileHandleInterface* handle = ref.get();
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

        // a pipe and the console give what they have: asking again could sleep with data already here
        if (static_cast<size_t>(bytesRead) < chunk || handle->type() != FileHandleInterface::Type::DiskFile) break;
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
        handle->release();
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

SyscallResult SyscallHandler::handleDup2(const SyscallContext& ctx)
{
    SyscallResult result;

    int oldFd = static_cast<int>(ctx.arg0);
    int newFd = static_cast<int>(ctx.arg1);
    Process* current = K_PROC_MANAGER->getCurrentThread()->getProcess();
    result.returnValue = static_cast<Word>(current->duplicateFileHandle(oldFd, newFd) ? newFd : -1);
    return result;
}

SyscallResult SyscallHandler::handleSeek(const SyscallContext& ctx)
{
    SyscallResult result;

    int fd = static_cast<int>(ctx.arg0);
    int offset = static_cast<int>(ctx.arg1);
    int whence = static_cast<int>(ctx.arg2);

    Process* current = K_PROC_MANAGER->getCurrentThread()->getProcess();
    FileRef ref(current->getFileHandle(fd));
    FileHandleInterface* handle = ref.get();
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
    FileRef ref(current->getFileHandle(fd));
    FileHandleInterface* handle = ref.get();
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

SyscallResult SyscallHandler::handleSleep(const SyscallContext& ctx)
{
    Word ms = ctx.arg0;
    if (ms == 0) return this->handleYield(ctx);
    Alarm::sleep(ms);
    // a signal ends the sleep early, it does not start over
    K_PROC_MANAGER->getCurrentThread()->setInterrupted(false);
    return SyscallResult();
}

SyscallResult SyscallHandler::handleYield(const SyscallContext&)
{
    K_SCHEDULER->yield();
    return SyscallResult();
}

SyscallResult SyscallHandler::handleNice(const SyscallContext& ctx)
{
    SyscallResult result;

    Process* current = K_PROC_MANAGER->getCurrentThread()->getProcess();
    // clamped first: the sum cannot overflow
    int range = NICE_MAX - NICE_MIN;
    int inc = klib::max(-range, klib::min(static_cast<int>(ctx.arg0), range));
    // another thread of the process may do the same
    SpinGuard guard(ProcessManager::lock);
    current->setNice(klib::max(NICE_MIN, klib::min(current->getNice() + inc, NICE_MAX)));
    result.returnValue = static_cast<Word>(current->getNice());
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
        Process* current = K_PROC_MANAGER->getCurrentThread()->getProcess();
        current->lockSpace();
        bool mapped = Kernel::translateCurrentRead(vaddr, paddr);
        if (mapped) FB_HAL->copyFromPhys(done, paddr, chunk);
        current->unlockSpace();
        if (!mapped)
        {
            result.returnValue = static_cast<Word>(-1);
            return result;
        }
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

SyscallResult SyscallHandler::handleFutexWait(const SyscallContext& ctx)
{
    SyscallResult result;

    Addr addr = ctx.arg0;
    Word expected = ctx.arg1;
    Process* current = K_PROC_MANAGER->getCurrentThread()->getProcess();
    if (addr % sizeof(Word) != 0)
    {
        result.returnValue = static_cast<Word>(-1);
        return result;
    }

    current->lockSpace();
    Addr paddr = 0;
    Word value = 0;
    // an unmapped address kills the process like any bad pointer
    bool mapped = Kernel::translateCurrentRead(addr, paddr);
    // whoever changes the word wakes after that, and needs the futex lock: held from the read until we sleep
    if (mapped)
    {
        Futex::lock.acquire();
        PhysMem::copyOut(paddr, &value, sizeof(value));
    }
    current->unlockSpace();
    if (!mapped)
    {
        result.returnValue = static_cast<Word>(-1);
        return result;
    }

    if (value != expected) result.returnValue = static_cast<Word>(-1);
    else if (Futex::wait(Futex::key(current, addr))) result.returnValue = 0;
    Futex::lock.release();
    return result;
}

SyscallResult SyscallHandler::handleFutexWake(const SyscallContext& ctx)
{
    SyscallResult result;

    Addr addr = ctx.arg0;
    int count = static_cast<int>(ctx.arg1);
    if (addr % sizeof(Word) != 0)
    {
        result.returnValue = static_cast<Word>(-1);
        return result;
    }

    Process* current = K_PROC_MANAGER->getCurrentThread()->getProcess();
    result.returnValue = static_cast<Word>(Futex::wake(Futex::key(current, addr), count));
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

SyscallResult SyscallHandler::handleFork(const SyscallContext&)
{
    SyscallResult result;

    result.returnValue = static_cast<Word>(K_PROC_MANAGER->fork());
    if (result.returnValue == static_cast<Word>(-1)) LOG(SYSCALL, ERROR, "Fork failed");
    return result;
}

SyscallResult SyscallHandler::handleGetPID(const SyscallContext&)
{
    SyscallResult result;

    result.returnValue = static_cast<Word>(K_PROC_MANAGER->getCurrentThread()->getProcess()->getPID());
    return result;
}

SyscallResult SyscallHandler::handleExec(const SyscallContext& ctx)
{
    SyscallResult result;
    result.returnValue = static_cast<Word>(-1);

    klib::String commandLine;
    if (!Kernel::readGuestString(ctx.arg0, commandLine, MAX_FILE_NAME_LENGTH)) return result;

    result.keepFrame = Loader::exec(commandLine);
    if (!result.keepFrame) LOG(SYSCALL, ERROR, "Exec failed for file: " + commandLine);
    return result;
}

SyscallResult SyscallHandler::handlePipe(const SyscallContext& ctx)
{
    SyscallResult result;
    result.returnValue = static_cast<Word>(-1);

    Addr fds = ctx.arg0;
    Process* current = K_PROC_MANAGER->getCurrentThread()->getProcess();
    Pipe* pipe = Pipe::create();
    if (pipe == nullptr) return result;

    FileHandleInterface* reader = new PipeReadHandle(pipe);
    FileHandleInterface* writer = new PipeWriteHandle(pipe);
    int in = current->addFileHandle(reader);
    int out = current->addFileHandle(writer);
    if (in == -1 || out == -1)
    {
        // no free fd: give back what got none, and the other one
        if (in == -1) reader->release();
        else current->closeFileHandle(in);
        if (out == -1) writer->release();
        else current->closeFileHandle(out);
        return result;
    }

    // a bad pointer kills the process, which closes both
    if (!Kernel::storeGuestWord(fds, in) || !Kernel::storeGuestWord(fds + 4, out)) return result;
    result.returnValue = 0;
    return result;
}

SyscallResult SyscallHandler::handleCreateProcessIO(const SyscallContext& ctx)
{
    SyscallResult result;
    result.returnValue = static_cast<Word>(-1);

    klib::String filename;
    if (!Kernel::readGuestString(ctx.arg0, filename, MAX_FILE_NAME_LENGTH)) return result;

    int inFd = static_cast<int>(ctx.arg1);
    int outFd = static_cast<int>(ctx.arg2);
    Process* current = K_PROC_MANAGER->getCurrentThread()->getProcess();
    // loading sleeps for the disk, another thread may close the fds meanwhile
    FileRef inRef(current->getFileHandle(inFd));
    FileRef outRef(current->getFileHandle(outFd));
    FileHandleInterface* in = inRef.get();
    FileHandleInterface* out = outRef.get();
    if ((inFd != -1 && in == nullptr) || (outFd != -1 && out == nullptr)) return result;

    int createdPID = Loader::loadELF(filename, in, out);
    if (createdPID == -1) LOG(SYSCALL, ERROR, "Create process failed for file: " + filename);
    result.returnValue = static_cast<Word>(createdPID);
    return result;
}

SyscallResult SyscallHandler::handleShmMap(const SyscallContext& ctx)
{
    SyscallResult result;

    klib::String name;
    if (!Kernel::readGuestString(ctx.arg0, name, MAX_FILE_NAME_LENGTH)) return result;
    result.returnValue = SharedMemory::map(K_PROC_MANAGER->getCurrentThread()->getProcess(), name, ctx.arg1);
    return result;
}

SyscallResult SyscallHandler::handleShmUnmap(const SyscallContext& ctx)
{
    SyscallResult result;

    bool ok = SharedMemory::unmap(K_PROC_MANAGER->getCurrentThread()->getProcess(), ctx.arg0);
    result.returnValue = static_cast<Word>(ok ? 0 : -1);
    return result;
}

SyscallResult SyscallHandler::handleMmap(const SyscallContext& ctx)
{
    SyscallResult result;

    Process* current = K_PROC_MANAGER->getCurrentThread()->getProcess();
    // arg0, the address, is only a hint and is not used
    result.returnValue = current->mmap(ctx.arg1, ctx.arg2, ctx.arg3, static_cast<int>(ctx.arg4), static_cast<int>(ctx.arg5));
    return result;
}

SyscallResult SyscallHandler::handleMunmap(const SyscallContext& ctx)
{
    SyscallResult result;

    bool ok = K_PROC_MANAGER->getCurrentThread()->getProcess()->munmap(ctx.arg0, ctx.arg1);
    result.returnValue = static_cast<Word>(ok ? 0 : -1);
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

    Word exitCode = 0;
    bool cached = false;
    {
        SpinGuard guard(ProcessManager::lock);
        cached = K_PROC_MANAGER->exitCodes.count(targetPID) > 0;
        if (cached)
        {
            exitCode = static_cast<Word>(K_PROC_MANAGER->exitCodes[targetPID]);
        }
        else
        {
            bool validPID = (targetPID >= 0) && (targetPID < MAX_PROCESS) && K_PROC_MANAGER->processList[targetPID]->isActive();

            // invalid PID
            if (!validPID)
            {
                LOG(SYSCALL, ERROR, "Join failed: invalid or inactive PID " + klib::toString(targetPID));
                result.returnValue = -1;
                return result;
            }

            // if process still running
            LOG(SYSCALL, INFO, "Thread " + klib::toString(current->getTID()) + " (PID " + klib::toString(current->getProcess()->getPID()) + ") waits for Process " + klib::toString(targetPID));
            // the exiting process wakes us with its exit code, so a recycled PID can never be joined by mistake
            if (!K_PROC_MANAGER->processList[targetPID]->getExitWaiters().sleep(ProcessManager::lock, &exitCode)) return result;
        }
    }

    if (statusPtr != 0 && !Kernel::storeGuestWord(statusPtr, exitCode))
    {
        result.returnValue = static_cast<Word>(-1);
        return result;
    }

    result.returnValue = 1;
    if (cached) LOG(SYSCALL, INFO, "Join instantly reaped cached Exit Code for PID " + klib::toString(targetPID));
    return result;
}

SyscallResult SyscallHandler::handleExit(const SyscallContext& ctx)
{
    // reset status
    SyscallResult result;

    Word exitCode = ctx.arg0;
    Process* proc = K_PROC_MANAGER->getCurrentThread()->getProcess();

    K_PROC_MANAGER->endProcess(proc, static_cast<int>(exitCode), ProcessEnd::Exit);

    return result;
}

SyscallResult SyscallHandler::handleKill(const SyscallContext& ctx)
{
    SyscallResult result;

    int pid = static_cast<int>(ctx.arg0);
    int signum = static_cast<int>(ctx.arg1);
    SpinGuard guard(ProcessManager::lock);
    if (pid < 0 || pid >= MAX_PROCESS || !K_PROC_MANAGER->processList[pid]->isActive() || signum <= 0 || signum >= NUM_SIGNALS)
    {
        LOG(SYSCALL, ERROR, "Kill failed: invalid or inactive PID " + klib::toString(pid) + " or signal " + klib::toString(signum));
        result.returnValue = static_cast<Word>(-1);
        return result;
    }

    LOG(SYSCALL, INFO, "Kill PID " + klib::toString(pid) + " with signal " + klib::toString(signum));
    K_PROC_MANAGER->sendSignal(K_PROC_MANAGER->processList[pid], signum);
    return result;
}

SyscallResult SyscallHandler::handleSignal(const SyscallContext& ctx)
{
    SyscallResult result;
    result.returnValue = static_cast<Word>(-1);

    int signum = static_cast<int>(ctx.arg0);
    Addr handler = ctx.arg1;
    Addr trampoline = ctx.arg2;
    Process* current = K_PROC_MANAGER->getCurrentThread()->getProcess();
    if (signum <= 0 || signum >= NUM_SIGNALS || signum == SIGNAL_KILL) return result;
    if (handler != SIGNAL_DEFAULT && handler != SIGNAL_IGNORE && !current->isExecutable(handler)) return result;
    if (!current->isExecutable(trampoline)) return result;

    SpinGuard guard(ProcessManager::lock);
    result.returnValue = current->getSignalHandler(signum);
    current->setSignalHandler(signum, handler);
    current->setSignalTrampoline(trampoline);
    return result;
}

SyscallResult SyscallHandler::handleSigreturn(const SyscallContext&)
{
    SyscallResult result;

    Thread* current = K_PROC_MANAGER->getCurrentThread();
    if (!current->isInHandler())
    {
        result.returnValue = static_cast<Word>(-1);
        return result;
    }
    current->leaveHandler();
    LOG(SYSCALL, INFO, "Thread " + klib::toString(current->getTID()) + " (PID " + klib::toString(current->getProcess()->getPID()) + ") returns from its signal handler");
    result.keepFrame = true;
    return result;
}
