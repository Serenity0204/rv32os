#pragma once
#include "Hash.hpp"
#include <cstddef>

namespace klib
{
    // heap allocated, NUL terminated byte string (the part of the standard string the kernel uses)
    class String
    {
    public:
        String() = default;
        String(const char* text);
        String(const char* text, size_t length);
        String(const String& other);
        String(String&& other) noexcept;
        ~String();

        String& operator=(const String& other);
        String& operator=(String&& other) noexcept;
        String& operator=(const char* text);

        String& operator+=(const String& other);
        String& operator+=(const char* text);
        String& operator+=(char c);
        void append(const char* text, size_t length);

        inline const char* c_str() const { return (this->buffer != nullptr) ? this->buffer : ""; }
        inline const char* data() const { return this->c_str(); }
        inline size_t size() const { return this->length; }
        inline bool empty() const { return this->length == 0; }
        inline char operator[](size_t index) const { return this->buffer[index]; }

        void clear();
        void reserve(size_t newCapacity);

    private:
        char* buffer = nullptr;
        size_t length = 0;
        // bytes usable for characters, the terminator takes one more
        size_t capacity = 0;
    };

    String operator+(const String& lhs, const String& rhs);
    String operator+(const String& lhs, const char* rhs);
    String operator+(const char* lhs, const String& rhs);
    String operator+(const String& lhs, char rhs);
    // a temporary on the left is extended in place (long log message chains)
    String operator+(String&& lhs, const String& rhs);
    String operator+(String&& lhs, const char* rhs);
    String operator+(String&& lhs, char rhs);

    bool operator==(const String& lhs, const String& rhs);
    bool operator==(const String& lhs, const char* rhs);
    inline bool operator!=(const String& lhs, const String& rhs) { return !(lhs == rhs); }
    inline bool operator!=(const String& lhs, const char* rhs) { return !(lhs == rhs); }

    template <>
    struct Hash<String>
    {
        inline size_t operator()(const String& key) const { return hashBytes(key.c_str(), key.size()); }
    };
}
