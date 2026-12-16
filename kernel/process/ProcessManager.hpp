#pragma once
#include "HashMap.hpp"
#include "Platform.hpp"
#include "Process.hpp"
#include "String.hpp"
#include "Vector.hpp"

class ProcessManager
{
public:
    klib::HashMap<int, int> exitCodes;
    // Maps PID -> List of Threads waiting for that PID to exit
    klib::HashMap<int, klib::Vector<Thread*>> processWaiters;

    klib::Vector<Process*> processList;
    klib::Vector<Thread*> activeThreads;
    Thread* current[MAX_HARTS] = {};

public:
    ProcessManager();
    ~ProcessManager();
    Thread* getCurrentThread();
    Thread* getCurrentThreadOrNull();
    void setCurrentThread(Thread* thread);
    bool isCurrentOnOtherHart(Thread* thread);
    bool hasRunningOnOtherHart();
    bool killProcess(int pid);
    bool createProcess(const klib::String& filename);
    bool terminateProcess(int pid, int exitCode, bool crashed);

    void removeActiveThread(Thread* thread);
    void reapTerminatedThreads();
    // force: also when a hart's current still points at the dead thread (shutdown)
    void finishPendingTeardowns(bool force = false);

    bool hasConsoleWaiters();
    // READY again, their read ecall runs again
    void wakeConsoleWaiters();
};
