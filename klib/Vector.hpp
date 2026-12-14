#pragma once
#include "Utility.hpp"
#include <cstddef>
#include <new>

namespace klib
{
    // growable array, the part of the standard vector the kernel uses (same member names).
    // storage comes from operator new, elements are constructed in place
    template <typename T>
    class Vector
    {
    public:
        Vector() = default;

        explicit Vector(size_t count)
        {
            this->resize(count);
        }

        Vector(size_t count, const T& value)
        {
            this->assign(count, value);
        }

        Vector(const Vector& other)
        {
            this->copyFrom(other);
        }

        Vector(Vector&& other) noexcept : items(other.items), count(other.count), capacity(other.capacity)
        {
            other.items = nullptr;
            other.count = 0;
            other.capacity = 0;
        }

        ~Vector()
        {
            this->clear();
            ::operator delete(this->items);
        }

        Vector& operator=(const Vector& other)
        {
            if (this == &other) return *this;
            this->clear();
            this->copyFrom(other);
            return *this;
        }

        Vector& operator=(Vector&& other) noexcept
        {
            if (this == &other) return *this;
            this->clear();
            ::operator delete(this->items);
            this->items = other.items;
            this->count = other.count;
            this->capacity = other.capacity;
            other.items = nullptr;
            other.count = 0;
            other.capacity = 0;
            return *this;
        }

        inline T& operator[](size_t index) { return this->items[index]; }
        inline const T& operator[](size_t index) const { return this->items[index]; }

        inline T* data() { return this->items; }
        inline const T* data() const { return this->items; }
        inline size_t size() const { return this->count; }
        inline bool empty() const { return this->count == 0; }

        inline T* begin() { return this->items; }
        inline T* end() { return this->items + this->count; }
        inline const T* begin() const { return this->items; }
        inline const T* end() const { return this->items + this->count; }

        inline T& front() { return this->items[0]; }
        inline T& back() { return this->items[this->count - 1]; }
        inline const T& front() const { return this->items[0]; }
        inline const T& back() const { return this->items[this->count - 1]; }

        void push_back(const T& value)
        {
            // value may live inside this vector, copy it before the storage moves
            if (this->count == this->capacity)
            {
                T copy(value);
                this->grow(this->count + 1);
                new (&this->items[this->count]) T(klib::move(copy));
            }
            else
            {
                new (&this->items[this->count]) T(value);
            }
            this->count++;
        }

        void push_back(T&& value)
        {
            if (this->count == this->capacity)
            {
                T moved(klib::move(value));
                this->grow(this->count + 1);
                new (&this->items[this->count]) T(klib::move(moved));
            }
            else
            {
                new (&this->items[this->count]) T(klib::move(value));
            }
            this->count++;
        }

        void pop_back()
        {
            this->count--;
            this->items[this->count].~T();
        }

        void clear()
        {
            for (size_t i = 0; i < this->count; ++i) this->items[i].~T();
            this->count = 0;
        }

        void reserve(size_t newCapacity)
        {
            if (newCapacity > this->capacity) this->reallocate(newCapacity);
        }

        // new elements are value initialized (zero for plain structs), like the standard vector
        void resize(size_t newCount)
        {
            this->shrinkTo(newCount);
            if (newCount > this->capacity) this->grow(newCount);
            // plain bytes and structs: value initialized means zeroed, one memset (block buffers are 4KB)
            if (__is_trivial(T) && newCount > this->count)
            {
                __builtin_memset(static_cast<void*>(this->items + this->count), 0, (newCount - this->count) * sizeof(T));
                this->count = newCount;
            }
            for (; this->count < newCount; ++this->count) new (&this->items[this->count]) T();
        }

        void resize(size_t newCount, const T& value)
        {
            this->shrinkTo(newCount);
            if (newCount > this->capacity) this->grow(newCount);
            for (; this->count < newCount; ++this->count) new (&this->items[this->count]) T(value);
        }

        void assign(size_t newCount, const T& value)
        {
            this->clear();
            this->resize(newCount, value);
        }

        // removes the element at pos, returns the position of the next one
        T* erase(T* pos)
        {
            return this->erase(pos, pos + 1);
        }

        T* erase(T* first, T* last)
        {
            size_t from = static_cast<size_t>(first - this->items);
            size_t removed = static_cast<size_t>(last - first);
            if (removed == 0) return first;
            for (size_t i = from; i + removed < this->count; ++i) this->items[i] = klib::move(this->items[i + removed]);
            this->shrinkTo(this->count - removed);
            return this->items + from;
        }

        // drops every element pred is true for (keeping the order), returns how many were dropped
        template <typename Pred>
        size_t removeIf(Pred pred)
        {
            size_t kept = 0;
            for (size_t i = 0; i < this->count; ++i)
            {
                if (pred(this->items[i])) continue;
                if (kept != i) this->items[kept] = klib::move(this->items[i]);
                kept++;
            }
            size_t removed = this->count - kept;
            this->shrinkTo(kept);
            return removed;
        }

    private:
        T* items = nullptr;
        size_t count = 0;
        size_t capacity = 0;

        void copyFrom(const Vector& other)
        {
            this->reserve(other.count);
            for (size_t i = 0; i < other.count; ++i) new (&this->items[i]) T(other.items[i]);
            this->count = other.count;
        }

        void shrinkTo(size_t newCount)
        {
            while (this->count > newCount) this->pop_back();
        }

        // at least needed slots, doubling
        void grow(size_t needed)
        {
            size_t newCapacity = (this->capacity == 0) ? 4 : this->capacity * 2;
            if (newCapacity < needed) newCapacity = needed;
            this->reallocate(newCapacity);
        }

        void reallocate(size_t newCapacity)
        {
            T* newItems = static_cast<T*>(::operator new(newCapacity * sizeof(T)));
            for (size_t i = 0; i < this->count; ++i)
            {
                new (&newItems[i]) T(klib::move(this->items[i]));
                this->items[i].~T();
            }
            ::operator delete(this->items);
            this->items = newItems;
            this->capacity = newCapacity;
        }
    };
}
