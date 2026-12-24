#pragma once

#include "HAL.hpp"
#include "Loader.hpp"
#include "PageReplacementPolicy.hpp"
#include "PhysicalMemoryManager.hpp"
#include "ProcessManager.hpp"
#include "Scheduler.hpp"
#include "Spinlock.hpp"
#include "String.hpp"
#include "SwapManager.hpp"
#include "SyscallHandler.hpp"
#include "Vector.hpp"
#include "VFSInterface.hpp"
#include "VirtualMemoryManager.hpp"
#include "WaitQueue.hpp"

class HAL;

class Kernel
{
private:
    // kernel core components
    static Scheduler* scheduler;
    static ProcessManager* procManager;
    static PhysicalMemoryManager* pmm;
    static SyscallHandler* syscalls;
    static VirtualMemoryManager* vmm;
    static SwapManager* swap;

    // filesystem related
    static PageReplacementPolicy* pageReplacementPolicy;
    static VFSInterface* vfs;

    // hardware abstraction
    static HAL* hal;

    // big kernel lock: held by the hart that runs kernel code
    static Spinlock bigLock;
    static Word numHarts;
    // bit h: hart h waits in idle(); only touched under the big kernel lock
    static Word idleMask;
    // bit h: the timer of hart h is disarmed, a new quantum starts on its way to U-mode
    static Word quantumEndedMask;
    // threads in read() waiting for console input
    static WaitQueue consoleWaiters;

public:
    Kernel() = delete;

    static void initKernelSubsystem(HAL* hal, Addr ramSize);

    static inline void lock() { Kernel::bigLock.acquire(); }
    static inline void unlock() { Kernel::bigLock.release(); }

    static inline void setNumHarts(Word n) { Kernel::numHarts = n; }
    static inline Word getNumHarts() { return Kernel::numHarts; }

    static inline HAL* getHAL() { return Kernel::hal; }
    static inline Scheduler* getScheduler() { return Kernel::scheduler; }
    static inline ProcessManager* getProcManager() { return Kernel::procManager; }
    static inline PhysicalMemoryManager* getPMM() { return Kernel::pmm; }
    static inline SyscallHandler* getSyscalls() { return Kernel::syscalls; }
    static inline VirtualMemoryManager* getVMM() { return Kernel::vmm; }
    static inline SwapManager* getSwap() { return Kernel::swap; }
    static inline PageReplacementPolicy* getPageReplacementPolicy() { return Kernel::pageReplacementPolicy; }
    static inline VFSInterface* getVFS() { return Kernel::vfs; }

    // trap from U-mode: dispatches on mcause, returns the trap frame to resume; userExitInstret is instret when U-mode stopped
    static TrapFrame* handleTrap(uint64_t userExitInstret);
    [[noreturn]] static void handleKernelTrap();
    // frame to resume the current thread with
    static TrapFrame* enterUser();
    static void endQuantum();
    [[noreturn]] static void shutdown(Word exitCode);

    static void handleSyscall(SyscallID id);
    static void handlePageFault(Addr faultAddr, AccessType access);
    static void handleFatalTrap(Word cause, Word tval);
    static void handleTimerInterrupt();
    // read(STDIN) with nothing buffered: the current thread sleeps until the console interrupt
    static void waitForConsole();
    static inline bool hasConsoleWaiters() { return !Kernel::consoleWaiters.empty(); }
    // wfi until a timer kick or console input, without the big kernel lock
    static void idle();
    static void wakeIdleHarts();
    static void handleExternalInterrupt();

    // Fault-aware guest memory access for syscall handlers.
    // These walk the current process page table in software (the MMU is
    // not involved); a non resident page goes through the VMM like a page
    // fault. Returns false when the access failed and the process was
    // killed (caller must return -1 WITHOUT setting result.error, or the
    // error path will try to kill an already-dead process and PANIC).
    static bool loadGuestByte(Addr addr, Byte& out);
    static bool storeGuestByte(Addr addr, Byte value);
    static bool storeGuestWord(Addr addr, Word value);
    static bool copyFromGuest(Addr addr, klib::Vector<Byte>& out, size_t n);
    static bool copyToGuest(Addr addr, const klib::Vector<Byte>& in);
    // also returns false (process alive) when no terminator is found within maxLen
    static bool readGuestString(Addr addr, klib::String& out, size_t maxLen);
    // same page walk for a thread that is not running; false on an invalid address, nobody is killed
    // the physical address of a readable user address of the current thread (paged in); kills the process when it is invalid
    static bool translateCurrentRead(Addr addr, Addr& paddr);
    static bool storeThreadWord(Thread* thread, Addr addr, Word value);
    static bool storeThreadBytes(Thread* thread, Addr addr, const Byte* data, size_t n);

private:
    static PTE* resolvePage(Thread* thread, Addr addr, AccessType access);
    static bool translateGuest(Thread* thread, Addr addr, AccessType access, Addr& paddr);
    static bool copyGuest(Thread* thread, Addr addr, Byte* data, size_t n, bool toGuest);
    static void killCurrentProcess();
};
