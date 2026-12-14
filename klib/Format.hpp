#pragma once
#include "String.hpp"
#include <cstdarg>
#include <cstddef>
#include <cstdint>

// number formatting and a small printf: conversions %d %i %u %x %X %s %c %p %%, flags '-' and '0',
// a field width, length modifiers l, ll and z
namespace klib
{
    String toString(int value);
    String toString(unsigned int value);
    String toString(long value);
    String toString(unsigned long value);
    String toString(long long value);
    String toString(unsigned long long value);

    // "0x" and lowercase digits without padding, like a hex stream
    String toHex(uint32_t value);

    // like vsnprintf: writes at most size - 1 characters plus the terminator,
    // returns the length the whole output would have
    int kvsnprintf(char* buffer, size_t size, const char* format, va_list args);
    int ksnprintf(char* buffer, size_t size, const char* format, ...) __attribute__((format(printf, 3, 4)));
    String format(const char* format, ...) __attribute__((format(printf, 1, 2)));

    // kprintf output (the kernel console), dropped until a sink is set
    using PrintSink = void (*)(const char* text, size_t length);
    void setPrintSink(PrintSink sink);
    int kprintf(const char* format, ...) __attribute__((format(printf, 1, 2)));
}
