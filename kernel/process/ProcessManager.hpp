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
    // process slots (active, killed, exit code), exit codes, thread lists, fd tables, signal handlers, the join conditions and process stats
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
    // kill, with the lock held: ignored, the default action ends the process, or posted for its handler
    void sendSignal(Process* process, int signum);
    // on the way to U-mode: makes the current thread run the handler of a pending signal
    void deliverSignal();
    // ends the current thread, the last live one of its process also finishes the process
    [[noreturn]] void exitThread(int exitCode);
    bool hasLiveThread();
    // the current thread is the main one and no other of its process is alive: only it could create one
    bool isOnlyMainThread();

private:
    static bool hasLiveThread(Process* process, const Thread* except = nullptr);
    // to the first live thread, waking it from an interruptible sleep; the lock held
    static void postSignals(Process* process, Word signals, const Thread* except = nullptr);
    // the default action of a signal, the lock held
    void endBySignal(Process* process, int signum);
    // returns with the lock held
    void finishProcess(Process* process);
};
