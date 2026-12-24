// futex_wait and futex_wake, and the mutexes built on them: many of them, trylock and unlock by a stranger.
#include "stdio.h"
#include "sync.h"
#include "syscall.h"

#define WAITERS 4
#define MUTEXES 20000

static int failures = 0;
// 64 bytes apart: the kernel puts both words in one wait queue
static int gate[32];
static int arrived = 0;
static int woken[2];
static mtx_t held;
static mutex_t handle;

static void check(int ok, const char* what)
{
    if (ok) return;
    putstr("[Main] FAILURE: ");
    putstr(what);
    putstr("\n");
    failures++;
}

static void delay(int loops)
{
    for (volatile int i = 0; i < loops; i++);
}

static int count(int* counter)
{
    return __atomic_load_n(counter, __ATOMIC_SEQ_CST);
}

static void sleeper(void* arg)
{
    int word = (int)arg;
    __atomic_add_fetch(&arrived, 1, __ATOMIC_SEQ_CST);
    check(futex_wait(&gate[word * 16], 0) == 0, "futex_wait returns 0 when woken");
    __atomic_add_fetch(&woken[word], 1, __ATOMIC_SEQ_CST);
}

// wakes exactly n sleepers of the word, waiting for them to fall asleep
static void wake(int word, int n)
{
    int done = 0;
    while (done < n)
    {
        int now = futex_wake(&gate[word * 16], n - done);
        check(now >= 0 && now <= n - done, "futex_wake wakes at most count");
        done += now;
    }
}

static void stranger(void* arg)
{
    (void)arg;
    check(mtx_unlock(&held) == -1, "unlock by a stranger");
    check(mtx_trylock(&held) == -1, "trylock of a held mutex");
}

static void leaver(void* arg)
{
    (void)arg;
    mtx_lock(&held);
    mutex_lock(&handle);
}

static int child(char mode)
{
    mutex_t mine = mutex_create();
    if (mode == 'u') mutex_unlock(&mine);            // not the owner
    if (mode == 'b') futex_wait((int*)4, 0);         // unmapped address
    putstr("[Child] FAILURE: still running\n");
    return 1;
}

int main(int argc, char** argv)
{
    if (argc > 1) return child(argv[1][0]);

    int word = 5;
    check(futex_wait(&word, 4) == -1, "futex_wait on another value");
    check(futex_wait((int*)((char*)&word + 1), 5) == -1, "futex_wait on an unaligned address");
    check(futex_wake(&word, 10) == 0, "futex_wake with nobody waiting");
    check(futex_wake((int*)((char*)&word + 2), 1) == -1, "futex_wake on an unaligned address");

    int tids[WAITERS];
    for (int i = 0; i < WAITERS; i++) tids[i] = thread_create(sleeper, (void*)(i == WAITERS - 1));
    while (count(&arrived) != WAITERS);
    // the other word first: its single sleeper must be the one that wakes
    wake(1, 1);
    while (count(&woken[1]) != 1);
    delay(20000);
    check(count(&woken[0]) == 0, "futex_wake takes only its own word");
    check(futex_wake(&gate[0], 0) == 0, "futex_wake of none");
    wake(0, 2);
    while (count(&woken[0]) < 2);
    delay(20000);
    check(count(&woken[0]) == 2, "futex_wake of two");
    wake(0, 1);
    for (int i = 0; i < WAITERS; i++) thread_join(tids[i]);
    check(count(&woken[0]) == 3 && count(&woken[1]) == 1, "every sleeper woke once");

    int made = 0;
    for (int i = 0; i < MUTEXES; i++)
    {
        mutex_t lock = mutex_create();
        if (lock < 0) break;
        mutex_lock(&lock);
        mutex_unlock(&lock);
        made++;
    }
    check(made == MUTEXES, "many mutexes");

    check(mtx_trylock(&held) == 0, "trylock of a free mutex");
    check(mtx_trylock(&held) == -1, "trylock by the owner");
    thread_join(thread_create(stranger, 0));
    check(mtx_unlock(&held) == 0, "unlock by the owner");
    check(mtx_unlock(&held) == -1, "unlock of a free mutex");

    handle = mutex_create();
    thread_join(thread_create(leaver, 0));
    check(mtx_trylock(&held) == 0 && mtx_unlock(&held) == 0, "a returning thread releases its mutexes");
    mutex_lock(&handle);
    mutex_unlock(&handle);

    int status = 0;
    int pid = create_process("programs/test28.elf unlock");
    check(join_process(pid, &status) == 1 && status == -1, "mutex_unlock by a stranger ends the process");
    pid = create_process("programs/test28.elf bad");
    check(join_process(pid, &status) == 1 && status == -1, "futex_wait on an unmapped address");

    if (failures != 0) return 1;
    putstr("[Main] SUCCESS: futexes and mutexes.\n");
    return 0;
}
