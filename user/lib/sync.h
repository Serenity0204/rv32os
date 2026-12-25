#ifndef SYNC_H
#define SYNC_H

// Synchronisation on futexes: nothing enters the kernel unless a thread has to sleep or to be woken.
// Across processes (in shm_map memory) a sem_t with value 1 is the lock to use: the owner of a mtx_t, and so of
// what is built on one, is only unique inside a process.
// All-zero memory is a free mutex, rwlock or condition variable and an empty semaphore; barriers need barrier_init.
#include "stddef.h"
#include "syscall.h"

struct mtx;

// per thread, tp points at it; its address identifies the thread
typedef struct
{
    // mutexes the thread holds, released by thread_exit
    struct mtx* held;
} thread_self_t;

typedef struct mtx
{
    int state;
    thread_self_t* owner;
    struct mtx* next;
} mtx_t;

typedef struct
{
    int seq;
    int waiters;
} cond_t;

typedef struct
{
    int value;
    int waiters;
} sem_t;

typedef struct
{
    mtx_t mutex;
    cond_t readable;
    cond_t writable;
    int readers;
    int writer;
    int writersWaiting;
} rwlock_t;

typedef struct
{
    mtx_t mutex;
    cond_t full;
    int count;
    int arrived;
    unsigned int round;
} barrier_t;

// 0, mtx_trylock -1 when it is held; mtx_unlock -1 when the caller does not hold it
int mtx_lock(mtx_t* mutex);
int mtx_trylock(mtx_t* mutex);
int mtx_unlock(mtx_t* mutex);

// -1 when the caller does not hold the mutex; wake-ups may be spurious
int cond_wait(cond_t* cond, mtx_t* mutex);
void cond_signal(cond_t* cond);
void cond_broadcast(cond_t* cond);

void sem_init(sem_t* sem, int value);
void sem_wait(sem_t* sem);
// -1 instead of waiting
int sem_trywait(sem_t* sem);
void sem_post(sem_t* sem);

// a waiting writer keeps new readers out; rwlock_unlock is -1 when nobody holds the lock
void rwlock_read_lock(rwlock_t* lock);
void rwlock_write_lock(rwlock_t* lock);
int rwlock_unlock(rwlock_t* lock);

void barrier_init(barrier_t* barrier, int count);
// returns when count threads arrived: 1 in one of them, 0 in the others
int barrier_wait(barrier_t* barrier);

// for the library: a bare lock word and the per-thread data
void word_lock(int* state);
void word_unlock(int* state);
void thread_self_init(thread_self_t* self);
void thread_release_locks(void);

#endif
