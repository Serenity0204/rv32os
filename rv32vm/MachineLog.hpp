#pragma once
#include <cstdarg>
#include <cstdio>
#include <string>

// what the emulated hardware does, kept in host memory: the guest cannot see it and it does not go through the debug port
class MachineLog
{
public:
    static inline bool isEnabled() { return enabled; }
    static inline void enable() { enabled = true; }
    static inline const std::string& getText() { return text; }

    // one line, source is at most 9 characters like in the kernel log
    __attribute__((format(printf, 2, 3))) static void log(const char* source, const char* format, ...)
    {
        char line[256];
        int length = std::snprintf(line, sizeof(line), "[%-9s] ", source);
        va_list args;
        va_start(args, format);
        std::vsnprintf(line + length, sizeof(line) - length, format, args);
        va_end(args);
        text += line;
        text += '\n';
    }

private:
    static inline bool enabled = false;
    static inline std::string text;
};

// the arguments are only evaluated while the log is on
#define HWLOG(source, ...)                                 \
    do                                                     \
    {                                                      \
        if (__builtin_expect(MachineLog::isEnabled(), 0))  \
            MachineLog::log(source, __VA_ARGS__);          \
    } while (0)
