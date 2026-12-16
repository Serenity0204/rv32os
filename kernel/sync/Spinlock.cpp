#include "Spinlock.hpp"

void Spinlock::acquire()
{
    while (__atomic_exchange_n(&this->locked, 1, __ATOMIC_ACQUIRE) != 0)
    {
        while (__atomic_load_n(&this->locked, __ATOMIC_RELAXED) != 0)
        {
        }
    }
}

void Spinlock::release()
{
    __atomic_store_n(&this->locked, 0, __ATOMIC_RELEASE);
}
