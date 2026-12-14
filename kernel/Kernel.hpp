#pragma once

#include "HAL.hpp"
#include "Loader.hpp"
#include "PageReplacementPolicy.hpp"
#include "PhysicalMemoryManager.hpp"
#include "ProcessManager.hpp"
#include "Scheduler.hpp"
#include "String.hpp"
#include "SwapManager.hpp"
#include "SyscallHandler.hpp"
#include "Vector.hpp"
#include "VFSInterface.hpp"
#include "VirtualMemoryManager.hpp"

class HAL;

class Kernel
{
private:
    // kernel services, typed static pointers reached through the K_XXX macros (KernelAlias.hpp)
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

public:
    Kernel() = delete;

    static void initKernelSubsystem(HAL* hal);

    static inline HAL* getHal() { return Kernel::hal; }
    static inline Scheduler* getScheduler() { return Kernel::scheduler; }
    static inline ProcessManager* getProcManager() { return Kernel::procManager; }
    static inline PhysicalMemoryManager* getPmm() { return Kernel::pmm; }
    static inline SyscallHandler* getSyscalls() { return Kernel::syscalls; }
    static inline VirtualMemoryManager* getVmm() { return Kernel::vmm; }
    static inline SwapManager* getSwap() { return Kernel::swap; }
    static inline PageReplacementPolicy* getPageReplacementPolicy() { return Kernel::pageReplacementPolicy; }
    static inline VFSInterface* getVfs() { return Kernel::vfs; }

    // trap from U-mode, a syscall, fault or the timer / external interrupt (trap.S saved the registers and mepc in the current thread's trap frame,
    // userExitInstret is instret when U-mode stopped): dispatches on mcause and returns the trap frame
    // to resume; powers off once nothing is left to run
    static TrapFrame* handleTrap(uint64_t userExitInstret);
    // trap taken in M-mode: a kernel bug, panics with mcause/mepc/mtval
    [[noreturn]] static void handleKernelTrap();
    // trap frame of the thread to run next in U-mode (with newQuantum the timer is re-armed);
    // shuts down when every thread terminated or nothing can run
    static TrapFrame* enterUser(bool newQuantum);
    // stats on the debug port, then the machine powers off with exit code 0
    [[noreturn]] static void shutdown();

    static void handleSyscall(SyscallID id);
    // page fault trap: demand page through the VMM (which maps the page for the MMU) or kill on a protection fault
    static void handlePageFault(Addr faultAddr, AccessType access);
    // illegal instruction, misaligned, access fault, ebreak from U-mode: kill the process
    static void handleFatalTrap(Word cause, Word tval);
    // CLINT timer: re-arm for the next quantum (right before the trap return, after the scheduler ran)
    static void handleTimerInterrupt();
    // read(STDIN) with nothing buffered: BLOCKED until the console interrupt, the ecall is not stepped over and runs again then
    static void waitForConsole(Thread* thread);
    // UART RX interrupt: masked until a reader blocks again, every console waiter becomes READY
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
    // same page walk for a thread that is not running (a waiter being woken up),
    // false on an invalid address, nobody is killed
    static bool storeThreadWord(Thread* thread, Addr addr, Word value);

private:
    // trap frame of the RUNNING thread to resume, switching away from a thread that cannot run;
    // idles while threads wait for console input; nullptr when every thread terminated or nothing can ever run
    static TrapFrame* resumeFrame();
    // every runnable thread waits for console input: wfi until the UART interrupt (no trap, see Kernel.cpp)
    static void idle();
    static bool currentRunning();

    // makes the page of addr resident in the thread's process with the access allowed and returns its PTE,
    // nullptr when the access is invalid (the caller decides whether to kill)
    static PTE* resolvePage(Thread* thread, Addr addr, AccessType access);
    // physical address of a guest byte, false when the access is invalid
    static bool translateGuest(Thread* thread, Addr addr, AccessType access, Addr& paddr);
    // n bytes between data and the thread's address space, page by page
    static bool copyGuest(Thread* thread, Addr addr, Byte* data, size_t n, bool toGuest);
    static void killCurrentProcess();
};
