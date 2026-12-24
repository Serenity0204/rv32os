#include "sync.h"
#include "limits.h"
#include "stdlib.h"

// mutexes are never destroyed: a runaway loop must not fill the heap and the swap with them
#define MAX_MUTEXES 65536

thread_self_t mainThreadSelf;
static int mutexCount = 0;

static thread_self_t* threadSelf(void)
{
    thread_self_t* self;
    asm volatile("mv %0, tp" : "=r"(self));
    return self;
}

void thread_self_init(thread_self_t* self)
{
    self->held = NULL;
    asm volatile("mv tp, %0" : : "r"(self));
}

// the lock of Drepper's "Futexes are tricky": 0 free, 1 locked, 2 locked with waiters
void word_lock(int* state)
{
    int old = 0;
    if (__atomic_compare_exchange_n(state, &old, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return;
    if (old != 2) old = __atomic_exchange_n(state, 2, __ATOMIC_ACQUIRE);
    while (old != 0)
    {
        futex_wait(state, 2);
        old = __atomic_exchange_n(state, 2, __ATOMIC_ACQUIRE);
    }
}

void word_unlock(int* state)
{
    if (__atomic_exchange_n(state, 0, __ATOMIC_RELEASE) == 2) futex_wake(state, 1);
}

static void acquired(mtx_t* mutex)
{
    thread_self_t* self = threadSelf();
    __atomic_store_n(&mutex->owner, self, __ATOMIC_RELAXED);
    mutex->next = self->held;
    self->held = mutex;
}

int mtx_lock(mtx_t* mutex)
{
    word_lock(&mutex->state);
    acquired(mutex);
    return 0;
}

int mtx_trylock(mtx_t* mutex)
{
    int old = 0;
    if (!__atomic_compare_exchange_n(&mutex->state, &old, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return -1;
    acquired(mutex);
    return 0;
}

int mtx_unlock(mtx_t* mutex)
{
    thread_self_t* self = threadSelf();
    if (__atomic_load_n(&mutex->owner, __ATOMIC_RELAXED) != self) return -1;

    mtx_t** link = &self->held;
    while (*link != NULL && *link != mutex) link = &(*link)->next;
    if (*link == mutex) *link = mutex->next;
    __atomic_store_n(&mutex->owner, NULL, __ATOMIC_RELAXED);
    word_unlock(&mutex->state);
    return 0;
}

void thread_release_locks(void)
{
    thread_self_t* self = threadSelf();
    // a mutex that was overwritten while held is not ours any more: stop there
    while (self->held != NULL && mtx_unlock(self->held) == 0);
}

// the handle of a mutex_t is the address of a mtx_t
mutex_t mutex_create()
{
    if (__atomic_add_fetch(&mutexCount, 1, __ATOMIC_RELAXED) > MAX_MUTEXES) return -1;
    mtx_t* mutex = (mtx_t*)calloc(1, sizeof(mtx_t));
    if (mutex == NULL) return -1;
    return (mutex_t)mutex;
}

void mutex_lock(mutex_t* lock)
{
    if (lock == NULL || *lock <= 0) exit(-1);
    mtx_lock((mtx_t*)*lock);
}

void mutex_unlock(mutex_t* lock)
{
    if (lock == NULL || *lock <= 0 || mtx_unlock((mtx_t*)*lock) != 0) exit(-1);
}

int cond_wait(cond_t* cond, mtx_t* mutex)
{
    int seq = __atomic_load_n(&cond->seq, __ATOMIC_SEQ_CST);
    __atomic_add_fetch(&cond->waiters, 1, __ATOMIC_SEQ_CST);
    if (mtx_unlock(mutex) != 0)
    {
        __atomic_sub_fetch(&cond->waiters, 1, __ATOMIC_SEQ_CST);
        return -1;
    }
    // a signal since the unlock changed seq, then this does not sleep
    futex_wait(&cond->seq, seq);
    __atomic_sub_fetch(&cond->waiters, 1, __ATOMIC_SEQ_CST);
    mtx_lock(mutex);
    return 0;
}

static void condWake(cond_t* cond, int count)
{
    if (__atomic_load_n(&cond->waiters, __ATOMIC_SEQ_CST) == 0) return;
    __atomic_add_fetch(&cond->seq, 1, __ATOMIC_SEQ_CST);
    futex_wake(&cond->seq, count);
}

void cond_signal(cond_t* cond)
{
    condWake(cond, 1);
}

void cond_broadcast(cond_t* cond)
{
    condWake(cond, INT_MAX);
}

void sem_init(sem_t* sem, int value)
{
    sem->value = value;
    sem->waiters = 0;
}

int sem_trywait(sem_t* sem)
{
    int value = __atomic_load_n(&sem->value, __ATOMIC_SEQ_CST);
    while (value > 0)
    {
        // a failed exchange reloads value
        if (__atomic_compare_exchange_n(&sem->value, &value, value - 1, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) return 0;
    }
    return -1;
}

void sem_wait(sem_t* sem)
{
    while (sem_trywait(sem) != 0)
    {
        __atomic_add_fetch(&sem->waiters, 1, __ATOMIC_SEQ_CST);
        futex_wait(&sem->value, 0);
        __atomic_sub_fetch(&sem->waiters, 1, __ATOMIC_SEQ_CST);
    }
}

void sem_post(sem_t* sem)
{
    __atomic_add_fetch(&sem->value, 1, __ATOMIC_SEQ_CST);
    if (__atomic_load_n(&sem->waiters, __ATOMIC_SEQ_CST) != 0) futex_wake(&sem->value, 1);
}

void rwlock_read_lock(rwlock_t* lock)
{
    mtx_lock(&lock->mutex);
    while (lock->writer || lock->writersWaiting > 0) cond_wait(&lock->readable, &lock->mutex);
    lock->readers++;
    mtx_unlock(&lock->mutex);
}

void rwlock_write_lock(rwlock_t* lock)
{
    mtx_lock(&lock->mutex);
    lock->writersWaiting++;
    while (lock->writer || lock->readers > 0) cond_wait(&lock->writable, &lock->mutex);
    lock->writersWaiting--;
    lock->writer = 1;
    mtx_unlock(&lock->mutex);
}

int rwlock_unlock(rwlock_t* lock)
{
    mtx_lock(&lock->mutex);
    int result = 0;
    if (lock->writer)
        lock->writer = 0;
    else if (lock->readers > 0)
        lock->readers--;
    else
        result = -1;

    if (!lock->writer && lock->readers == 0)
    {
        if (lock->writersWaiting > 0)
            cond_signal(&lock->writable);
        else
            cond_broadcast(&lock->readable);
    }
    mtx_unlock(&lock->mutex);
    return result;
}

void barrier_init(barrier_t* barrier, int count)
{
    barrier_t empty = {0};
    empty.count = count;
    *barrier = empty;
}

int barrier_wait(barrier_t* barrier)
{
    mtx_lock(&barrier->mutex);
    unsigned int round = barrier->round;
    int last = ++barrier->arrived == barrier->count;
    if (last)
    {
        barrier->arrived = 0;
        barrier->round++;
        cond_broadcast(&barrier->full);
    }
    while (barrier->round == round) cond_wait(&barrier->full, &barrier->mutex);
    mtx_unlock(&barrier->mutex);
    return last;
}
