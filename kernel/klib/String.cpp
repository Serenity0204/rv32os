#include "String.hpp"
#include "Mem.hpp"
#include "Utility.hpp"

namespace klib
{
    String::String(const char* text)
    {
        this->append(text, klib::strLength(text));
    }

    String::String(const char* text, size_t length)
    {
        this->append(text, length);
    }

    String::String(const String& other)
    {
        this->append(other.c_str(), other.length);
    }

    String::String(String&& other) noexcept : buffer(other.buffer), length(other.length), capacity(other.capacity)
    {
        other.buffer = nullptr;
        other.length = 0;
        other.capacity = 0;
    }

    String::~String()
    {
        delete[] this->buffer;
    }

    String& String::operator=(const String& other)
    {
        if (this == &other) return *this;
        this->length = 0;
        this->append(other.c_str(), other.length);
        return *this;
    }

    String& String::operator=(String&& other) noexcept
    {
        if (this == &other) return *this;
        delete[] this->buffer;
        this->buffer = other.buffer;
        this->length = other.length;
        this->capacity = other.capacity;
        other.buffer = nullptr;
        other.length = 0;
        other.capacity = 0;
        return *this;
    }

    String& String::operator=(const char* text)
    {
        // text may point into this string
        String copy(text);
        *this = klib::move(copy);
        return *this;
    }

    String& String::operator+=(const String& other)
    {
        this->append(other.c_str(), other.length);
        return *this;
    }

    String& String::operator+=(const char* text)
    {
        this->append(text, klib::strLength(text));
        return *this;
    }

    String& String::operator+=(char c)
    {
        this->append(&c, 1);
        return *this;
    }

    void String::append(const char* text, size_t count)
    {
        if (this->length + count > this->capacity)
        {
            // text may point into this string, keep the old buffer until it is copied
            size_t newCapacity = (this->capacity == 0) ? 15 : this->capacity * 2 + 1;
            if (newCapacity < this->length + count) newCapacity = this->length + count;
            char* newBuffer = new char[newCapacity + 1];
            if (this->length > 0) klib::memCopy(newBuffer, this->buffer, this->length);
            if (count > 0) klib::memCopy(newBuffer + this->length, text, count);
            delete[] this->buffer;
            this->buffer = newBuffer;
            this->capacity = newCapacity;
        }
        else if (count > 0)
        {
            klib::memMove(this->buffer + this->length, text, count);
        }

        this->length += count;
        if (this->buffer != nullptr) this->buffer[this->length] = '\0';
    }

    void String::clear()
    {
        this->length = 0;
        if (this->buffer != nullptr) this->buffer[0] = '\0';
    }

    void String::reserve(size_t newCapacity)
    {
        if (newCapacity <= this->capacity) return;
        char* newBuffer = new char[newCapacity + 1];
        if (this->length > 0) klib::memCopy(newBuffer, this->buffer, this->length);
        newBuffer[this->length] = '\0';
        delete[] this->buffer;
        this->buffer = newBuffer;
        this->capacity = newCapacity;
    }

    String operator+(const String& lhs, const String& rhs)
    {
        String result;
        result.reserve(lhs.size() + rhs.size());
        result += lhs;
        result += rhs;
        return result;
    }

    String operator+(const String& lhs, const char* rhs)
    {
        String result(lhs);
        result += rhs;
        return result;
    }

    String operator+(const char* lhs, const String& rhs)
    {
        String result(lhs);
        result += rhs;
        return result;
    }

    String operator+(const String& lhs, char rhs)
    {
        String result(lhs);
        result += rhs;
        return result;
    }

    String operator+(String&& lhs, const String& rhs)
    {
        lhs += rhs;
        return klib::move(lhs);
    }

    String operator+(String&& lhs, const char* rhs)
    {
        lhs += rhs;
        return klib::move(lhs);
    }

    String operator+(String&& lhs, char rhs)
    {
        lhs += rhs;
        return klib::move(lhs);
    }

    bool operator==(const String& lhs, const String& rhs)
    {
        return lhs.size() == rhs.size() && klib::memCompare(lhs.c_str(), rhs.c_str(), lhs.size()) == 0;
    }

    bool operator==(const String& lhs, const char* rhs)
    {
        size_t length = klib::strLength(rhs);
        return lhs.size() == length && klib::memCompare(lhs.c_str(), rhs, length) == 0;
    }
}
