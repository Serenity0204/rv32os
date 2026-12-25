#pragma once
#include "Common.hpp"
#include "ConsoleHandle.hpp"
#include "FileHandleInterface.hpp"
#include "MappedArea.hpp"
#include "PTE.hpp"
#include "Segment.hpp"
#include "SleepLock.hpp"
#include "Spinlock.hpp"
#include "String.hpp"
#include "Sv32PageTable.hpp"
#include "Thread.hpp"
#include "Vector.hpp"
#include "WaitQueue.hpp"

// what started the end of a process
enum class ProcessEnd
{
    Exit,
    Crash,
    Kill
};

class Process
{
private:
    struct PCB
    {
        // info
        int pid;
        klib::String name;
        bool active;
        // the process is ending: its threads end themselves before they reach U-mode again
        bool killed;
        int exitCode;
        ProcessEnd end;

        // the address space lock: page table, hardware page table, segments, mmap areas and program break
        SleepLock spaceLock;

        // shared info
        PageTable* pageTable;
        Sv32PageTable* hwPageTable;
        klib::Vector<Segment> segments;
        // in no order, they do not overlap
        klib::Vector<MappedArea> areas;
        klib::Vector<Thread*> threads;
        klib::Vector<FileHandleInterface*> fdTable;
        FileHandleInterface* executable;
        Addr programBreak;
        // threads of other processes in join_process
        WaitQueue exitWaiters;

        // for stats
        uint64_t instructionsExecuted;
        // resident pages and swap slots, changed under the space lock
        size_t pages;

        // scheduling weight of all its threads, NICE_MIN..NICE_MAX
        int nice = 0;

        // signal dispositions and the user code a handler returns to, under ProcessManager::lock
        Addr signalHandlers[NUM_SIGNALS] = {};
        Addr signalTrampoline = 0;

        PCB(int id, klib::String n) : pid(id), name(n)
        {
            this->instructionsExecuted = 0;
            this->pages = 0;
            this->pageTable = new PageTable();
            this->hwPageTable = new Sv32PageTable();
            this->programBreak = HEAP_START;
            this->active = false;
            this->killed = false;
            this->exitCode = 0;
            this->end = ProcessEnd::Exit;
            this->executable = nullptr;

            this->fdTable.resize(FD_TABLE_SIZE); // all nullptr
            this->resetFileHandles();
        }

        void closeFileHandles()
        {
            for (FileHandleInterface*& handle : this->fdTable)
            {
                if (handle == nullptr) continue;
                handle->release();
                handle = nullptr;
            }
        }

        // closes whatever is open and gives fds 0..2 the console
        void resetFileHandles()
        {
            this->closeFileHandles();
            this->fdTable[0] = new ConsoleHandle(FileDescriptor::STDIN);
            this->fdTable[1] = new ConsoleHandle(FileDescriptor::STDOUT);
            this->fdTable[2] = new ConsoleHandle(FileDescriptor::STDERR);
        }

        ~PCB()
        {
            if (this->pageTable != nullptr) delete this->pageTable;
            if (this->hwPageTable != nullptr) delete this->hwPageTable;

            for (Thread* thread : this->threads) delete thread;
            this->threads.clear();

            for (FileHandleInterface* handle : this->fdTable)
            {
                if (handle != nullptr)
                    handle->release();
            }

            this->fdTable.clear();

            if (this->executable != nullptr) this->executable->release();
        }
    };

public:
    Process(int id, klib::String name);
    ~Process();

    Thread* createThread(Addr entryPC, Word arg0, Word arg1);

    // core memory and lifecycle management
    void wipeMemory();
    // takes a free slot, with ProcessManager::lock held: from here on it can be killed and joined
    void claim(const klib::String& newName);
    // fills a claimed slot
    void recycle(FileHandleInterface* executable);
    // a failed load: gives back what recycle and the loader took, and frees the slot
    void discard();
    // gives back the memory of the old program; its segments are recorded by the loader
    void replaceExecutable(FileHandleInterface* executable);
    // exec: only the main thread is alive, the finished ones free their slots
    void renameAndDropThreads(const klib::String& newName);
    // fork: the address space of the parent, its frames and swap slots shared until written; both space locks are held
    void copyMemory(Process* parent);
    // fork: the same open files; this process has no thread yet
    void copyFileHandles(Process* parent);

public:
    // address space lock, order: it comes before a file handle's
    inline void lockSpace() { this->pcb->spaceLock.acquire(); }
    inline bool tryLockSpace() { return this->pcb->spaceLock.tryAcquire(); }
    inline bool holdsSpace() const { return this->pcb->spaceLock.heldByCurrent(); }
    void unlockSpace();
    // nothing freed, and nobody who waits for memory needs this space: none is woken
    inline void unlockSpaceQuietly() { this->pcb->spaceLock.release(); }
    // counts the unlockSpace calls of all processes
    static Word spaceReleases();
    // sleeps until the next one, unless there was one since the count was seen
    static void waitForSpaceRelease(Word seen);
    static void wakeSpaceWaiters();

public:
    // the address, or MAP_FAILED
    Addr mmap(Word length, Word prot, Word flags, int fd, int offset);
    bool munmap(Addr addr, Word length);
    // the area that holds the address, nullptr when none does; with the space lock held
    const MappedArea* findArea(Addr addr) const;
    // in an executable ELF segment or mapping: where a thread or a handler may start; takes the space lock for a mapping
    bool isExecutable(Addr addr);

public:
    // getters and setters
    inline int getPID() const { return this->pcb->pid; }
    inline int getNice() const { return this->pcb->nice; }
    inline void setNice(int value) { this->pcb->nice = value; }
    inline klib::String getName() const { return this->pcb->name; }
    inline void setName(klib::String n) { this->pcb->name = n; }

    inline PageTable* getPageTable() { return this->pcb->pageTable; }
    inline Sv32PageTable* getHwPageTable() { return this->pcb->hwPageTable; }
    inline klib::Vector<Segment>& getSegments() { return this->pcb->segments; }
    inline klib::Vector<Thread*>& getThreads() { return this->pcb->threads; }
    inline FileHandleInterface* getExecutable() const { return this->pcb->executable; }
    inline WaitQueue& getExitWaiters() { return this->pcb->exitWaiters; }

    inline void setActive(bool val) { this->pcb->active = val; }
    inline bool isActive() const { return this->pcb->active; }

    inline void setKilled(int exitCode, ProcessEnd end)
    {
        this->pcb->killed = true;
        this->pcb->exitCode = exitCode;
        this->pcb->end = end;
    }
    inline bool isKilled() const { return this->pcb->killed; }
    inline int getExitCode() const { return this->pcb->exitCode; }
    inline ProcessEnd getEnd() const { return this->pcb->end; }

public:
    // signals, with ProcessManager::lock held
    inline Addr getSignalHandler(int signum) const { return this->pcb->signalHandlers[signum]; }
    inline void setSignalHandler(int signum, Addr handler) { this->pcb->signalHandlers[signum] = handler; }
    inline Addr getSignalTrampoline() const { return this->pcb->signalTrampoline; }
    inline void setSignalTrampoline(Addr address) { this->pcb->signalTrampoline = address; }
    // back to the default action, exec keeps the ignored ones
    void resetSignalHandlers(bool keepIgnored);
    void copySignalHandlers(const Process* parent);

public:
    // for stats
    inline void addInstructions(uint64_t count) { this->pcb->instructionsExecuted += count; }
    inline uint64_t getTotalInstructions() const { return this->pcb->instructionsExecuted; }
    inline size_t getPages() const { return this->pcb->pages; }
    inline void addPage() { this->pcb->pages++; }
    inline void removePage() { this->pcb->pages--; }

public:
    // file related
    int addFileHandle(FileHandleInterface* handle);
    // with a reference for the caller (FileRef)
    FileHandleInterface* getFileHandle(int fd);
    bool closeFileHandle(int fd);
    // puts a handle of someone else on a fd of the table, closing what was there
    void shareFileHandle(int fd, FileHandleInterface* handle);
    // dup2: false when oldFd is not open or newFd is out of range
    bool duplicateFileHandle(int oldFd, int newFd);
    inline void closeFileHandles() { this->pcb->closeFileHandles(); }

public:
    // heap related
    Addr sbrk(int increment);
    inline Addr getProgramBreak() const { return this->pcb->programBreak; }

private:
    int findFreeThreadSlot();
    static Addr getSlotStackTop(int slot);
    // with ProcessManager::lock held; returns what was there, to be released without the lock
    FileHandleInterface* replaceFileHandle(int fd, FileHandleInterface* handle);
    // gives up the frame or the swap slot behind a page table entry: the last user frees it
    void freePage(const PTE& pte);
    // drops the pages from vpn first up to end, with the space lock held
    void freePages(Addr first, Addr end);

private:
    PCB* pcb;
    static Spinlock releaseLock;
    static Word releases;
    static WaitQueue spaceReleased;
};
