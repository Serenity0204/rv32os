#include "Spinlock.hpp"
#ifdef LOCK_CHECK
#include "CSRAccess.hpp"
#include "KernelPanic.hpp"

// bit r: this hart holds a lock of rank r
static Word heldRanks[MAX_HARTS];

void checkNoSpinlockHeld(const char* reason)
{
    if (heldRanks[CSRAccess::read<CSR_MHARTID>()] >> (LOCK_RANK_KERNEL + 1)) PANIC(reason);
}
#endif

void Spinlock::acquire()
{
#ifdef LOCK_CHECK
    // before the wait, where a wrong order deadlocks; the panic report itself is not checked
    Word& held = heldRanks[CSRAccess::read<CSR_MHARTID>()];
    if (panicHart == 0 && (held >> this->rank) != 0) PANIC("Lock order violated");
    held |= 1u << this->rank;
#endif
    Word ticket = __atomic_fetch_add(&this->next, 1, __ATOMIC_RELAXED);
    while (__atomic_load_n(&this->serving, __ATOMIC_ACQUIRE) != ticket)
    {
    }
}

void Spinlock::release()
{
#ifdef LOCK_CHECK
    heldRanks[CSRAccess::read<CSR_MHARTID>()] &= ~(1u << this->rank);
#endif
    // only the holder writes serving
    __atomic_store_n(&this->serving, this->serving + 1, __ATOMIC_RELEASE);
}
