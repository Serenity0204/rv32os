#pragma once
#include "DebugPortDriver.hpp"
#include "String.hpp"

enum class LogLevel
{
    INFO,
    WARNING,
    ERROR,
    DEBUG
};

enum class LogSource
{
    KERNEL,
    SCHEDULER,
    SYSCALL,
    MMU,
    LOADER,
    CPU,
    INTERRUPT
};

class Logger
{
public:
    static Logger& getInstance()
    {
        return instance;
    }

    // Main Log Function
    void log(LogSource source, LogLevel level, const klib::String& message)
    {
        klib::String sourceStr = "";

        // Map Source to String
        switch (source)
        {
        case LogSource::KERNEL:
            sourceStr = "[KERNEL   ]";
            break;
        case LogSource::SCHEDULER:
            sourceStr = "[SCHEDULER]";
            break;
        case LogSource::SYSCALL:
            sourceStr = "[SYSCALL  ]";
            break;
        case LogSource::MMU:
            sourceStr = "[MMU      ]";
            break;
        case LogSource::LOADER:
            sourceStr = "[LOADER   ]";
            break;
        case LogSource::CPU:
            sourceStr = "[CPU      ]";
            break;
        case LogSource::INTERRUPT:
            sourceStr = "[INTERRUPT]";
            break;
        }

        if (this->port == nullptr) return;
        if (level == LogLevel::ERROR)
        {
            this->port->write(DEBUG_CHANNEL_LOG, sourceStr + " ERROR: " + message + "\n");
            return;
        }
        if (level == LogLevel::WARNING)
        {
            this->port->write(DEBUG_CHANNEL_LOG, sourceStr + " WARN: " + message + "\n");
            return;
        }
        this->port->write(DEBUG_CHANNEL_LOG, sourceStr + " " + message + "\n");
    }

    inline void setEnabled(bool val) { this->enabled = val; }
    inline bool isEnabled() const { return this->enabled; }
    inline void attach(DebugPortDriver* debugPort) { this->port = debugPort; }

private:
    Logger() = default;
    ~Logger() = default;
    DebugPortDriver* port = nullptr;
    bool enabled = false;
    // a static member: a function-local static would register its destructor through atexit (-fno-use-cxa-atexit)
    static Logger instance;
};

inline Logger Logger::instance;

#define LOG(source, level, msg)                                                 \
    do                                                                          \
    {                                                                           \
        if (Logger::getInstance().isEnabled())                                  \
            Logger::getInstance().log(LogSource::source, LogLevel::level, msg); \
    } while (0)
