#pragma once
#include "DebugPortDriver.hpp"
#include "SysConDriver.hpp"
#include <string>

[[noreturn]] inline void panic_impl(std::string reason, const char* file, int line)
{
    // straight to the devices, kernel state may be broken: message on the panic channel, then power off
    DebugPortDriver(DEBUGPORT_BASE).write(DEBUG_CHANNEL_PANIC, "[KERNEL PANIC] Message: \"" + reason + "\" (" + file + ":" + std::to_string(line) + ")\n");
    SysConDriver(SYSCON_BASE).halt(1);
}

#define PANIC(reason) panic_impl(reason, __FILE__, __LINE__)