#pragma once
#include <cstddef>

// freestanding replacements for the <utility> / <algorithm> helpers the kernel uses
namespace klib
{
    template <typename T>
    struct RemoveReference
    {
        using Type = T;
    };

    template <typename T>
    struct RemoveReference<T&>
    {
        using Type = T;
    };

    template <typename T>
    struct RemoveReference<T&&>
    {
        using Type = T;
    };

    template <typename T>
    inline typename RemoveReference<T>::Type&& move(T&& value)
    {
        return static_cast<typename RemoveReference<T>::Type&&>(value);
    }

    template <typename T>
    inline T&& forward(typename RemoveReference<T>::Type& value)
    {
        return static_cast<T&&>(value);
    }

    template <typename T>
    inline T&& forward(typename RemoveReference<T>::Type&& value)
    {
        return static_cast<T&&>(value);
    }

    template <typename T>
    inline const T& min(const T& a, const T& b)
    {
        return (b < a) ? b : a;
    }

    template <typename T>
    inline const T& max(const T& a, const T& b)
    {
        return (a < b) ? b : a;
    }

    template <typename T>
    inline void swap(T& a, T& b)
    {
        T tmp = klib::move(a);
        a = klib::move(b);
        b = klib::move(tmp);
    }

    template <typename A, typename B>
    struct Pair
    {
        A first;
        B second;
    };
}
