#pragma once
#include <cstddef>
#include <cstdint>

namespace klib
{
    // spreads every input bit over the result (murmur3 finalizer), the map masks the low bits
    inline size_t hashWord(uint32_t value)
    {
        value ^= value >> 16;
        value *= 0x85EBCA6Bu;
        value ^= value >> 13;
        value *= 0xC2B2AE35u;
        value ^= value >> 16;
        return static_cast<size_t>(value);
    }

    // FNV-1a over a byte string
    inline size_t hashBytes(const char* bytes, size_t length)
    {
        uint32_t hash = 2166136261u;
        for (size_t i = 0; i < length; ++i)
        {
            hash ^= static_cast<unsigned char>(bytes[i]);
            hash *= 16777619u;
        }
        return static_cast<size_t>(hash);
    }

    // key hashing for HashMap, specialized per key type
    template <typename K>
    struct Hash;

    template <>
    struct Hash<int>
    {
        inline size_t operator()(int key) const { return hashWord(static_cast<uint32_t>(key)); }
    };

    template <>
    struct Hash<unsigned int>
    {
        inline size_t operator()(unsigned int key) const { return hashWord(static_cast<uint32_t>(key)); }
    };

    // 64 bit keys fold both halves (long is 32 bit on rv32, where uint32_t is unsigned long)
    inline size_t hashWide(uint64_t value)
    {
        return hashWord(static_cast<uint32_t>(value) ^ static_cast<uint32_t>(value >> 32));
    }

    template <>
    struct Hash<long>
    {
        inline size_t operator()(long key) const { return hashWide(static_cast<uint64_t>(key)); }
    };

    template <>
    struct Hash<unsigned long>
    {
        inline size_t operator()(unsigned long key) const { return hashWide(static_cast<uint64_t>(key)); }
    };

    template <>
    struct Hash<long long>
    {
        inline size_t operator()(long long key) const { return hashWide(static_cast<uint64_t>(key)); }
    };

    template <>
    struct Hash<unsigned long long>
    {
        inline size_t operator()(unsigned long long key) const { return hashWide(static_cast<uint64_t>(key)); }
    };
}
