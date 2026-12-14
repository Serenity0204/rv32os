#pragma once
#include "Hash.hpp"
#include "Utility.hpp"
#include <cstddef>
#include <new>

namespace klib
{
    // hash map with open addressing (linear probing, backward shift on erase), replaces
    // the standard unordered_map and map (same member names, no ordering).
    // entries move when the table grows or an entry is erased: references and iterators are
    // only valid until the next insert of a new key or erase
    template <typename K, typename V, typename H = Hash<K>>
    class HashMap
    {
    public:
        struct Entry
        {
            K first;
            V second;
        };

        template <typename MapT, typename EntryT>
        class IteratorBase
        {
        public:
            IteratorBase(MapT* map, size_t index) : map(map), index(index)
            {
                this->skipFree();
            }

            inline EntryT& operator*() const { return this->map->slots[this->index]; }
            inline EntryT* operator->() const { return &this->map->slots[this->index]; }
            inline bool operator==(const IteratorBase& other) const { return this->index == other.index; }
            inline bool operator!=(const IteratorBase& other) const { return this->index != other.index; }

            IteratorBase& operator++()
            {
                this->index++;
                this->skipFree();
                return *this;
            }

        private:
            friend class HashMap;
            MapT* map;
            size_t index;

            void skipFree()
            {
                while (this->index < this->map->capacity && !this->map->used[this->index]) this->index++;
            }
        };

        using Iterator = IteratorBase<HashMap, Entry>;
        using ConstIterator = IteratorBase<const HashMap, const Entry>;

    public:
        HashMap() = default;
        HashMap(const HashMap&) = delete;
        HashMap& operator=(const HashMap&) = delete;

        ~HashMap()
        {
            this->clear();
            ::operator delete(this->slots);
            delete[] this->used;
        }

        inline size_t size() const { return this->numEntries; }
        inline bool empty() const { return this->numEntries == 0; }

        inline Iterator begin() { return Iterator(this, 0); }
        inline Iterator end() { return Iterator(this, this->capacity); }
        inline ConstIterator begin() const { return ConstIterator(this, 0); }
        inline ConstIterator end() const { return ConstIterator(this, this->capacity); }

        Iterator find(const K& key)
        {
            size_t index = 0;
            return this->locate(key, index) ? Iterator(this, index) : this->end();
        }

        ConstIterator find(const K& key) const
        {
            size_t index = 0;
            return this->locate(key, index) ? ConstIterator(this, index) : this->end();
        }

        inline size_t count(const K& key) const
        {
            size_t index = 0;
            return this->locate(key, index) ? 1 : 0;
        }

        // the key must be present
        inline V& at(const K& key) { return this->find(key)->second; }
        inline const V& at(const K& key) const { return this->find(key)->second; }

        // inserts a value initialized V when the key is missing
        V& operator[](const K& key)
        {
            size_t index = 0;
            if (this->locate(key, index)) return this->slots[index].second;

            // keep the load at most 3/4
            if ((this->numEntries + 1) * 4 > this->capacity * 3)
            {
                this->rehash((this->capacity == 0) ? 16 : this->capacity * 2);
                this->locate(key, index);
            }
            new (&this->slots[index]) Entry{key, V()};
            this->used[index] = true;
            this->numEntries++;
            return this->slots[index].second;
        }

        size_t erase(const K& key)
        {
            size_t index = 0;
            if (!this->locate(key, index)) return 0;
            this->eraseAt(index);
            return 1;
        }

        void erase(Iterator it)
        {
            this->eraseAt(it.index);
        }

        void clear()
        {
            for (size_t i = 0; i < this->capacity; ++i)
            {
                if (!this->used[i]) continue;
                this->slots[i].~Entry();
                this->used[i] = false;
            }
            this->numEntries = 0;
        }

    private:
        Entry* slots = nullptr;
        bool* used = nullptr;
        // a power of two (or 0)
        size_t capacity = 0;
        size_t numEntries = 0;

        inline size_t homeOf(const K& key) const { return H()(key) & (this->capacity - 1); }

        // true with the key's slot, false with the free slot where it would go
        bool locate(const K& key, size_t& index) const
        {
            if (this->capacity == 0) return false;
            size_t i = this->homeOf(key);
            while (this->used[i])
            {
                if (this->slots[i].first == key)
                {
                    index = i;
                    return true;
                }
                i = (i + 1) & (this->capacity - 1);
            }
            index = i;
            return false;
        }

        void eraseAt(size_t hole)
        {
            this->slots[hole].~Entry();
            this->used[hole] = false;
            this->numEntries--;

            // pull back every following entry of the run that may not sit behind the hole
            size_t mask = this->capacity - 1;
            size_t i = (hole + 1) & mask;
            while (this->used[i])
            {
                size_t home = this->homeOf(this->slots[i].first);
                // home cyclically in (hole, i]: the entry stays reachable where it is
                bool stays = (hole <= i) ? (hole < home && home <= i) : (hole < home || home <= i);
                if (!stays)
                {
                    new (&this->slots[hole]) Entry{klib::move(this->slots[i].first), klib::move(this->slots[i].second)};
                    this->used[hole] = true;
                    this->slots[i].~Entry();
                    this->used[i] = false;
                    hole = i;
                }
                i = (i + 1) & mask;
            }
        }

        void rehash(size_t newCapacity)
        {
            Entry* oldSlots = this->slots;
            bool* oldUsed = this->used;
            size_t oldCapacity = this->capacity;

            this->slots = static_cast<Entry*>(::operator new(newCapacity * sizeof(Entry)));
            this->used = new bool[newCapacity]();
            this->capacity = newCapacity;

            for (size_t i = 0; i < oldCapacity; ++i)
            {
                if (!oldUsed[i]) continue;
                size_t index = 0;
                this->locate(oldSlots[i].first, index);
                new (&this->slots[index]) Entry{klib::move(oldSlots[i].first), klib::move(oldSlots[i].second)};
                this->used[index] = true;
                oldSlots[i].~Entry();
            }
            ::operator delete(oldSlots);
            delete[] oldUsed;
        }
    };
}
