#pragma once
#include "HashMap.hpp"
#include "Platform.hpp"
#include "Process.hpp"
#include "Spinlock.hpp"
#include "String.hpp"
#include "Vector.hpp"

class ProcessManager
{
public:
    // process slots (active, killed, exit code), exit codes, thread lists, fd tables, the join conditions and process stats
    static Spinlock lock;

    klib::HashMap<int, int> exitCodes;
    klib::Vector<Process*> processList;
    Thread* current[MAX_HARTS] = {};

public:
    ProcessManager();
    ~ProcessManager();
    Thread* getCurrentThread();
    // nullptr at boot and in the scheduler loop
    Thread* getCurrentThreadOrNull();
    void setCurrentThread(Thread* thread);
    bool hasRunningOnOtherHart();
    bool createProcess(const klib::String& filename);
    // claims the first free slot from firstSlot on, -1 when there is none
    int claimSlot(int firstSlot, const klib::String& name);
    // copies the current process, returns the child's pid; -1 when not the main thread, no slot or no memory
    int fork();
    // starts the end of an active process, the first caller's code wins; sleeping threads are woken to end
    void endProcess(Process* process, int exitCode, ProcessEnd end);
    // the same with the lock held
    void endProcessLocked(Process* process, int exitCode, ProcessEnd end);
    // ends the current thread, the last live one of its process also finishes the process
    [[noreturn]] void exitThread(int exitCode);
    bool hasLiveThread();
    // the current thread is the main one and no other of its process is alive: only it could create one
    bool isOnlyMainThread();

private:
    static bool hasLiveThread(Process* process, const Thread* except = nullptr);
    // returns with the lock held
    void finishProcess(Process* process);
};
