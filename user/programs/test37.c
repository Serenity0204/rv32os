// The fair scheduler: equal nice values get equal shares, a higher one less, a woken thread runs soon
// and nobody starves. More computing threads than harts, so it holds with any number of them.
#include "stdio.h"
#include "syscall.h"

#define PROGRAM "programs/test37.elf "
#define THREADS 4
#define WORK 200000    // iterations of each thread of the child
#define ROUNDS 5
#define SPIN 20000     // iterations before the waker wakes: the sleeper is asleep by then
#define FEW_QUANTA 20000
#define OWN 100000

static volatile unsigned int counts[THREADS];
static volatile int stop = 0;
static volatile int asked = 0;
static volatile unsigned int mark = 0;
static int woken = 0;
static int failures = 0;

static void check(int ok, const char* what)
{
    if (ok) return;
    putstr("[Main] FAILURE: ");
    putstr(what);
    putstr("\n");
    failures++;
}

static void work(volatile unsigned int* counter, unsigned int limit)
{
    while (*counter < limit && !stop) (*counter)++;
}

static unsigned int total(void)
{
    return counts[0] + counts[1] + counts[2] + counts[3];
}

static void forever(void* arg)
{
    work(&counts[(int)arg], 0xFFFFFFFF);
}

static void bounded(void* arg)
{
    work(&counts[(int)arg], WORK);
}

// computes beside the parent's threads with the given nice value
static int child(int value)
{
    if (nice(value) != value) return 1;
    int tids[THREADS];
    for (int i = 1; i < THREADS; i++) tids[i] = thread_create(bounded, (void*)i);
    bounded(0);
    for (int i = 1; i < THREADS; i++) thread_join(tids[i]);
    return 0;
}

// how much the threads here (nice 0) compute while the child does its work, in percent of that work
static unsigned int share(const char* commandLine)
{
    int tids[THREADS];
    stop = 0;
    for (int i = 0; i < THREADS; i++) counts[i] = 0;
    for (int i = 0; i < THREADS; i++) tids[i] = thread_create(forever, (void*)i);
    int status = -1;
    int pid = create_process(commandLine);
    check(pid > 0 && join_process(pid, &status) == 1 && status == 0, "child");
    stop = 1;
    for (int i = 0; i < THREADS; i++) thread_join(tids[i]);
    for (int i = 0; i < THREADS; i++) check(counts[i] > total() / 10, "a computing thread starved");
    return total() / (THREADS * WORK / 100);
}

// the first one also wakes the sleeper when asked
static void computer(void* arg)
{
    int index = (int)arg;
    int spun = 0;
    while (!stop)
    {
        counts[index]++;
        if (index != 0 || asked == woken || ++spun < SPIN) continue;
        spun = 0;
        mark = total();
        __atomic_store_n(&woken, asked, __ATOMIC_SEQ_CST);
        futex_wake(&woken, 1);
    }
}

static void sleeper(void)
{
    int tids[THREADS - 1];
    stop = 0;
    for (int i = 0; i < THREADS; i++) counts[i] = 0;
    for (int i = 0; i < THREADS - 1; i++) tids[i] = thread_create(computer, (void*)i);
    for (int round = 1; round <= ROUNDS; round++)
    {
        asked = round;
        while (__atomic_load_n(&woken, __ATOMIC_SEQ_CST) != round) futex_wait(&woken, round - 1);
        check(total() - mark < FEW_QUANTA, "the woken thread waited too long");
    }
    // having slept must not let it keep the hart to itself
    unsigned int before = total();
    volatile unsigned int own = 0;
    while (own < OWN) own++;
    // their loop is longer: a fair share is about OWN
    check(total() - before > OWN / 2, "the others starved after a wake-up");
    stop = 1;
    for (int i = 0; i < THREADS - 1; i++) thread_join(tids[i]);
}

int main(int argc, char** argv)
{
    if (argc > 1)
    {
        if (argv[1][0] == 'z') return nice(0); // zero
        return child(argv[1][0] - '0');
    }

    check(nice(0) == 0, "nice at the start");
    check(nice(100) == 19 && nice(-100) == -20, "nice is clamped");
    check(nice(23) == 3, "nice adds");
    int status = -1;
    int pid = create_process(PROGRAM "zero");
    check(pid > 0 && join_process(pid, &status) == 1 && status == 0, "a child starts at nice 0");
    check(nice(-3) == 0, "nice subtracts");

    unsigned int equal = share(PROGRAM "0");
    check(equal > 65 && equal < 150, "equal shares");
    // the weights of nice 0 and 5 are 1024 and 335: about 300 percent, more when the kernel's own time is large
    unsigned int lower = share(PROGRAM "5");
    check(lower > 200 && lower < 800, "a smaller share for nice 5");

    sleeper();

    if (failures != 0) return 1;
    putstr("[Main] SUCCESS: fair shares and nice.\n");
    return 0;
}
