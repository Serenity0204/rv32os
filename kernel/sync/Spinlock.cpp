#include "Spinlock.hpp"

void Spinlock::acquire()
{
    Word ticket = __atomic_fetch_add(&this->next, 1, __ATOMIC_RELAXED);
    while (__atomic_load_n(&this->serving, __ATOMIC_ACQUIRE) != ticket)
    {
    }
}

void Spinlock::release()
{
    // only the holder writes serving
    __atomic_store_n(&this->serving, this->serving + 1, __ATOMIC_RELEASE);
}
