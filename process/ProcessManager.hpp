#pragma once
#include "HashMap.hpp"
#include "Process.hpp"
#include "String.hpp"
#include "Vector.hpp"

class ProcessManager
{
public:
    // Maps PID -> Exit Code, kept until the slot is recycled
    klib::HashMap<int, int> exitCodes;
    // Maps PID -> List of Threads waiting for that PID to exit
    klib::HashMap<int, klib::Vector<Thread*>> processWaiters;

    klib::Vector<Process*> processList;
    klib::Vector<Thread*> activeThreads;
    int currentThreadIndex = -1;

public:
    ProcessManager();
    ~ProcessManager();
    Thread* getCurrentThread();
    bool killProcess(int pid);
    bool createProcess(const klib::String& filename);
    bool terminateProcess(int pid, int exitCode, bool crashed);

    // activeThreads maintenance, keeps currentThreadIndex pointing at the same thread
    void removeActiveThread(Thread* thread);
    void reapTerminatedThreads();

    // threads blocked in read(STDIN)
    bool hasConsoleWaiters();
    // READY again, their read ecall runs again
    void wakeConsoleWaiters();
};
