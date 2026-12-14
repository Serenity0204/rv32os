#pragma once
#include "DebugPortDriver.hpp"
#include "Format.hpp"
#include "String.hpp"
#include "SysConDriver.hpp"
#include "Utility.hpp"

[[noreturn]] inline void panic_impl(const klib::String& reason, const char* file, int line)
{
    // straight to the devices, kernel state may be broken: the message is formatted on the stack
    // (cut at the buffer size), written to the panic channel, then the machine powers off
    char message[512];
    int length = klib::ksnprintf(message, sizeof(message), "[KERNEL PANIC] Message: \"%s\" (%s:%d)\n", reason.c_str(), file, line);
    size_t shown = klib::min(static_cast<size_t>(length), sizeof(message) - 1);
    DebugPortDriver(DEBUGPORT_BASE).write(DEBUG_CHANNEL_PANIC, message, shown);
    SysConDriver(SYSCON_BASE).halt(1);
}

#define PANIC(reason) panic_impl(reason, __FILE__, __LINE__)
