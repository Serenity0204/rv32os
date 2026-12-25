// sleep_ms and yield: sleepers wake on time and in order, a kill ends a sleep, yield hands the hart over.
#include "stdio.h"
#include "syscall.h"

#define PROGRAM "programs/test34.elf "
#define KILLED 137
// what a loaded host may add to a sleep
#define SLACK 1500
#define LONG_SLEEP 60000
#define SLEEPERS 4
#define HANDOFFS 500

static int failures = 0;
static const int durations[SLEEPERS] = {300, 100, 400, 200};
static int order[SLEEPERS];
static int awake = 0;
static int stop = 0;
static unsigned int computed = 0;
static int turn = 0;
static int spins = 0;

static void check(int ok, const char* what)
{
    if (ok) return;
    putstr("[Main] FAILURE: ");
    putstr(what);
    putstr("\n");
    failures++;
}

// sleeps and reports whether that took about as long as asked
static int sleptFor(unsigned int ms)
{
    unsigned int start = time_ms();
    sleep_ms(ms);
    unsigned int elapsed = time_ms() - start;
    return elapsed >= ms && elapsed < ms + SLACK;
}

static void sleeper(void* arg)
{
    int index = (int)arg;
    check(sleptFor(durations[index]), "a thread's sleep");
    order[__atomic_fetch_add(&awake, 1, __ATOMIC_SEQ_CST)] = index;
}

static void computer(void* arg)
{
    (void)arg;
    while (!__atomic_load_n(&stop, __ATOMIC_SEQ_CST)) __atomic_add_fetch(&computed, 1, __ATOMIC_SEQ_CST);
}

// waits for its turn with yield, then passes it on
static void player(void* arg)
{
    int me = (int)arg;
    for (int i = 0; i < HANDOFFS; i++)
    {
        while (__atomic_load_n(&turn, __ATOMIC_SEQ_CST) != me)
        {
            __atomic_add_fetch(&spins, 1, __ATOMIC_SEQ_CST);
            yield();
        }
        __atomic_store_n(&turn, 1 - me, __ATOMIC_SEQ_CST);
    }
}

static void longSleeper(void* arg)
{
    sleep_ms((unsigned int)arg);
}

// two sleepers, the main thread first in line unless the argument says otherwise
static int child(const char* mode)
{
    int shortFirst = mode[0] == 's';
    thread_create(longSleeper, (void*)(LONG_SLEEP * 2));
    sleep_ms(shortFirst ? 200 : LONG_SLEEP);
    putstr("[Child] FAILURE: still running\n");
    return 1;
}

static void killCase(const char* commandLine, const char* what)
{
    int pid = create_process(commandLine);
    check(pid > 0, what);
    sleep_ms(30);
    unsigned int start = time_ms();
    int status = -1;
    check(kill(pid, SIGKILL) == 0 && join_process(pid, &status) == 1 && status == KILLED, what);
    check(time_ms() - start < SLACK, what);
}

int main(int argc, char** argv)
{
    if (argc > 1) return child(argv[1]);

    sleep_ms(0);
    yield();
    check(sleptFor(1), "sleep 1 ms");
    check(sleptFor(20), "sleep 20 ms");
    check(sleptFor(150), "sleep 150 ms");

    int tids[SLEEPERS];
    for (int i = 0; i < SLEEPERS; i++) tids[i] = thread_create(sleeper, (void*)i);
    for (int i = 0; i < SLEEPERS; i++) thread_join(tids[i]);
    check(order[0] == 1 && order[1] == 3 && order[2] == 0 && order[3] == 2, "sleepers wake in order");

    int tid = thread_create(computer, 0);
    check(sleptFor(100), "sleep beside a computing thread");
    __atomic_store_n(&stop, 1, __ATOMIC_SEQ_CST);
    thread_join(tid);
    check(computed > 0, "the computing thread ran");

    killCase(PROGRAM "long", "kill a sleeping process");
    // the killed sleeper's alarm was the next one: the sleeper behind it must still wake
    unsigned int start = time_ms();
    tid = thread_create(longSleeper, (void*)400);
    killCase(PROGRAM "short", "kill the next sleeper to wake");
    thread_join(tid);
    check(time_ms() - start >= 400 && time_ms() - start < 400 + SLACK, "the sleeper behind a killed one");

    // without yield each handoff takes the rest of a quantum on one hart, many tries instead of about one
    int first = thread_create(player, (void*)0);
    int second = thread_create(player, (void*)1);
    thread_join(first);
    thread_join(second);
    check(spins < HANDOFFS * 2 * 6, "yield alternates two threads");

    if (failures != 0) return 1;
    putstr("[Main] SUCCESS: sleep and yield.\n");
    return 0;
}
