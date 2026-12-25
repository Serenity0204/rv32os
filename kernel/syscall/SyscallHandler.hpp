#pragma once
#include "SyscallDefinition.hpp"

class SyscallHandler
{
public:
    SyscallHandler() = default;
    ~SyscallHandler() = default;
    SyscallResult dispatch(const SyscallContext& ctx);

private:
    // process related
    SyscallResult handleExit(const SyscallContext& ctx);
    SyscallResult handleWrite(const SyscallContext& ctx);
    SyscallResult handleRead(const SyscallContext& ctx);
    SyscallResult handleOpen(const SyscallContext& ctx);
    SyscallResult handleClose(const SyscallContext& ctx);
    SyscallResult handleCreate(const SyscallContext& ctx);
    SyscallResult handleSbrk(const SyscallContext& ctx);
    SyscallResult handleCreateProcess(const SyscallContext& ctx);
    SyscallResult handleJoinProcess(const SyscallContext& ctx);
    SyscallResult handleKill(const SyscallContext& ctx);
    SyscallResult handleSignal(const SyscallContext& ctx);
    SyscallResult handleSigreturn(const SyscallContext& ctx);
    SyscallResult handleFork(const SyscallContext& ctx);
    SyscallResult handleGetPID(const SyscallContext& ctx);
    SyscallResult handleExec(const SyscallContext& ctx);

    // threads related
    SyscallResult handleThreadCreate(const SyscallContext& ctx);
    SyscallResult handleThreadExit(const SyscallContext& ctx);
    SyscallResult handleThreadJoin(const SyscallContext& ctx);

    // futex related
    SyscallResult handleFutexWait(const SyscallContext& ctx);
    SyscallResult handleFutexWake(const SyscallContext& ctx);

    // file positioning + wall-clock (synchronous, never blocks)
    SyscallResult handleSeek(const SyscallContext& ctx);
    SyscallResult handleTell(const SyscallContext& ctx);
    SyscallResult handleDup2(const SyscallContext& ctx);
    SyscallResult handleTimeMs(const SyscallContext& ctx);

    // pipes
    SyscallResult handlePipe(const SyscallContext& ctx);
    SyscallResult handleCreateProcessIO(const SyscallContext& ctx);

    // shared memory
    SyscallResult handleShmMap(const SyscallContext& ctx);
    SyscallResult handleShmUnmap(const SyscallContext& ctx);

    // private mappings
    SyscallResult handleMmap(const SyscallContext& ctx);
    SyscallResult handleMunmap(const SyscallContext& ctx);

    // giving up the hart
    SyscallResult handleSleep(const SyscallContext& ctx);
    SyscallResult handleYield(const SyscallContext& ctx);
    SyscallResult handleNice(const SyscallContext& ctx);

    // framebuffer and keyboard
    SyscallResult handleFbInfo(const SyscallContext& ctx);
    SyscallResult handleFbPresent(const SyscallContext& ctx);
    SyscallResult handleKeyPoll(const SyscallContext& ctx);
};