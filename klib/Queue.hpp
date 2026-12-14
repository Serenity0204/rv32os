#pragma once
#include "Utility.hpp"
#include <cstddef>
#include <new>

namespace klib
{
    // FIFO on a ring buffer that doubles when full (member names as in the standard queue)
    template <typename T>
    class Queue
    {
    public:
        Queue() = default;
        Queue(const Queue&) = delete;
        Queue& operator=(const Queue&) = delete;

        ~Queue()
        {
            this->clear();
            ::operator delete(this->slots);
        }

        inline bool empty() const { return this->count == 0; }
        inline size_t size() const { return this->count; }
        inline T& front() { return this->slots[this->head]; }
        inline const T& front() const { return this->slots[this->head]; }

        void push(const T& value)
        {
            if (this->count == this->capacity)
            {
                // value may live inside this queue, copy it before the storage moves
                T copy(value);
                this->grow();
                new (&this->slots[this->indexOf(this->count)]) T(klib::move(copy));
            }
            else
            {
                new (&this->slots[this->indexOf(this->count)]) T(value);
            }
            this->count++;
        }

        void pop()
        {
            this->slots[this->head].~T();
            this->head = (this->head + 1) % this->capacity;
            this->count--;
        }

        void clear()
        {
            while (!this->empty()) this->pop();
            this->head = 0;
        }

    private:
        T* slots = nullptr;
        size_t capacity = 0;
        size_t head = 0;
        size_t count = 0;

        inline size_t indexOf(size_t offset) const { return (this->head + offset) % this->capacity; }

        void grow()
        {
            size_t newCapacity = (this->capacity == 0) ? 8 : this->capacity * 2;
            T* newSlots = static_cast<T*>(::operator new(newCapacity * sizeof(T)));
            // unwrap: the oldest element goes to slot 0
            for (size_t i = 0; i < this->count; ++i)
            {
                T& old = this->slots[this->indexOf(i)];
                new (&newSlots[i]) T(klib::move(old));
                old.~T();
            }
            ::operator delete(this->slots);
            this->slots = newSlots;
            this->capacity = newCapacity;
            this->head = 0;
        }
    };
}
