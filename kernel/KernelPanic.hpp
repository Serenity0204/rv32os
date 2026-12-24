#pragma once
#include "CSRAccess.hpp"
#include "DebugPortDriver.hpp"
#include "Format.hpp"
#include "String.hpp"
#include "SysConDriver.hpp"
#include "Utility.hpp"

// hart id + 1 of the panicking hart, 0 while there is none
inline Word panicHart = 0;

// no heap use from here to the power off: it may be exhausted or broken
[[noreturn]] inline void panic_impl(const char* reason, const char* file, int line)
{
    Word self = CSRAccess::read<CSR_MHARTID>() + 1;
    Word owner = 0;
    if (!__atomic_compare_exchange_n(&panicHart, &owner, self, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
    {
        // another hart is reporting and will power off
        if (owner != self)
            for (;;) asm volatile("wfi");
        // panic while reporting: nothing is formatted again
        const char again[] = "\n[KERNEL PANIC] Message: \"panic during a panic\"\n";
        DebugPortDriver(DEBUGPORT_BASE).write(DEBUG_CHANNEL_PANIC, again, sizeof(again) - 1);
        SysConDriver(SYSCON_BASE).halt(1);
    }

    // straight to the devices, kernel state may be broken: the message is formatted on the stack
    char message[512];
    int length = klib::ksnprintf(message, sizeof(message), "[KERNEL PANIC] Message: \"%s\" (%s:%d)\n", reason, file, line);
    size_t shown = klib::min(static_cast<size_t>(length), sizeof(message) - 1);
    DebugPortDriver(DEBUGPORT_BASE).write(DEBUG_CHANNEL_PANIC, message, shown);
    SysConDriver(SYSCON_BASE).halt(1);
}

// for callers that build their message, only while the heap is fine
[[noreturn]] inline void panic_impl(const klib::String& reason, const char* file, int line)
{
    panic_impl(reason.c_str(), file, line);
}

#define PANIC(reason) panic_impl(reason, __FILE__, __LINE__)
