// copy-on-write under memory pressure: a parent and its forked children rewrite shared pages; with "oom" one child runs out.
// ram: 8
#include "stdio.h"
#include "sync.h"
#include "syscall.h"

#define PAGE 4096
#define WORDS (PAGE / (int)sizeof(int))
// more than half of the frame pool with 8 MB of RAM; four copies still fit in RAM and swap
#define DATA_PAGES 600
#define CHILDREN 3
#define ROUNDS 3
#define KILLED 137
#define STEP (64 * 1024)

static int failures = 0;

static void check(int ok, const char* what)
{
    if (ok) return;
    putstr("[Main] FAILURE: ");
    putstr(what);
    putstr("\n");
    failures++;
}

static void fill(int* data, int seed)
{
    for (int page = 0; page < DATA_PAGES; page++) data[page * WORDS] = data[page * WORDS + WORDS - 1] = seed + page;
}

static void verify(const int* data, int seed, const char* what)
{
    for (int page = 0; page < DATA_PAGES; page++)
    {
        if (data[page * WORDS] == seed + page && data[page * WORDS + WORDS - 1] == seed + page) continue;
        check(0, what);
        return;
    }
}

// until everybody has arrived that many times
static void meet(int* arrived, int times)
{
    int target = times * (CHILDREN + 1);
    if (__atomic_add_fetch(arrived, 1, __ATOMIC_SEQ_CST) == target) futex_wake(arrived, CHILDREN + 1);
    int value;
    while ((value = __atomic_load_n(arrived, __ATOMIC_SEQ_CST)) < target) futex_wait(arrived, value);
}

// every process rewrites all pages with its own pattern, all copies exist at once
static void rounds(int* data, int* arrived, int who)
{
    verify(data, 0, "the parent's pattern");
    for (int round = 1; round <= ROUNDS; round++)
    {
        int seed = (who + 1) * 1000000 + round * 10000;
        fill(data, seed);
        meet(arrived, round);
        verify(data, seed, "the own pattern");
    }
}

static void pressure(int* data)
{
    fill(data, 0);
    // as much again, given back: part of the data is in swap when the fork happens
    int* other = sbrk(DATA_PAGES * PAGE);
    check((int)other != -1, "sbrk");
    fill(other, 5);
    sbrk(-DATA_PAGES * PAGE);

    int* arrived = shm_map("test39", sizeof(int));
    int pids[CHILDREN];
    for (int i = 0; i < CHILDREN; i++)
    {
        pids[i] = fork();
        if (pids[i] == 0)
        {
            rounds(data, arrived, i + 1);
            exit(failures);
        }
        check(pids[i] > 0, "fork");
    }
    rounds(data, arrived, 0);
    for (int i = 0; i < CHILDREN; i++)
    {
        int status = -1;
        check(join_process(pids[i], &status) == 1 && status == 0, "a child");
    }
    shm_unmap(arrived);
}

// both threads of the hog take memory, so one may be waiting for it when the process is killed
static void eater(void* arg)
{
    (void)arg;
    while (1)
    {
        char* p = sbrk(STEP);
        if ((int)p == -1) exit(1);
        for (int i = 0; i < STEP; i += PAGE) p[i] = 1;
    }
}

// the child that grows is killed, the ones it shares pages with are not
static void outOfMemory(int* data)
{
    fill(data, 0);
    int fds[2];
    check(pipe(fds) == 0, "a pipe");
    int keeper = fork();
    if (keeper == 0)
    {
        close(fds[1]);
        // copies the shared pages while the hog grows
        verify(data, 0, "the keeper's pages");
        fill(data, 7);
        char c;
        // returns once the hog is gone
        check(read(fds[0], &c, 1) == 0, "the end of the pipe");
        verify(data, 7, "the keeper's copies");
        exit(failures);
    }
    close(fds[0]);
    int hog = fork();
    if (hog == 0)
    {
        close(fds[1]);
        thread_create(eater, 0);
        eater(0);
    }
    verify(data, 0, "the parent's pages");
    fill(data, 3);
    int status = -1;
    check(hog > 0 && join_process(hog, &status) == 1 && status == KILLED, "the hog");
    verify(data, 3, "the parent's copies");
    close(fds[1]);
    status = -1;
    check(keeper > 0 && join_process(keeper, &status) == 1 && status == 0, "the keeper");
    fill(data, 9);
    verify(data, 9, "the parent's writes");
}

int main(int argc, char** argv)
{
    (void)argv;
    int* data = sbrk(DATA_PAGES * PAGE);
    check((int)data != -1, "sbrk");

    if (argc > 1) outOfMemory(data);
    else pressure(data);

    if (failures != 0) return 1;
    putstr("[Main] SUCCESS: copy-on-write under pressure.\n");
    return 0;
}
