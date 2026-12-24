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
    klib::Vector<Process*> processList;
    Thread* current[MAX_HARTS] = {};

public:
    ProcessManager();
    ~ProcessManager();
    Thread* getCurrentThread();
    void setCurrentThread(Thread* thread);
    bool isCurrentOnOtherHart(Thread* thread);
    bool hasRunningOnOtherHart();
    bool killProcess(int pid);
    bool createProcess(const klib::String& filename);
    bool terminateProcess(int pid, int exitCode, bool crashed);

    // TERMINATED and out of its queue; its kernel stack goes now, or in Scheduler::run when a hart is on it
    void terminateThread(Thread* thread);
    bool hasLiveThread();
    // force: also when a hart's current still points at the dead thread (shutdown)
    void finishPendingTeardowns(bool force = false);
};
