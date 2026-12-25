// Running out of RAM and swap kills the program that uses the most memory, everyone else goes on.
// ram: 8
#include "stdio.h"
#include "syscall.h"

#define PROGRAM "programs/test33.elf "
#define FILE_NAME "test33.txt"
#define PAGE 4096
#define WORDS (PAGE / (int)sizeof(int))
#define KILLED 137
#define HOG (16 * 1024 * 1024)  // the whole heap: more than the frame pool and swap together
#define BIG (10 * 1024 * 1024)  // fits, but not together with MORE
#define HELD (1024 * 1024)      // what a survivor keeps
#define MORE (3 * 1024 * 1024)
#define STEP (64 * 1024)
#define ROUNDS 4

static int failures = 0;

static void check(int ok, const char* what)
{
    if (ok) return;
    putstr("[Main] FAILURE: ");
    putstr(what);
    putstr("\n");
    failures++;
}

static int* fill(int bytes, int seed)
{
    int* heap = sbrk(bytes);
    check((int)heap != -1, "sbrk");
    for (int page = 0; page < bytes / PAGE; page++) heap[page * WORDS] = heap[page * WORDS + WORDS - 1] = seed + page;
    return heap;
}

static void verify(const int* heap, int bytes, int seed)
{
    for (int page = 0; page < bytes / PAGE; page++)
    {
        if (heap[page * WORDS] == seed + page && heap[page * WORDS + WORDS - 1] == seed + page) continue;
        check(0, "memory content");
        return;
    }
}

// both threads of the hog take memory, so one may be waiting for it when the process is killed
static void eater(void* arg)
{
    (void)arg;
    for (int taken = 0; taken < HOG; taken += STEP)
    {
        char* p = sbrk(STEP);
        if ((int)p == -1) break;
        for (int i = 0; i < STEP; i += PAGE) p[i] = 1;
    }
}

static void spinner(void* arg)
{
    (void)arg;
    while (1);
}

static int child(char mode)
{
    if (mode == 'h') // hog: killed by its own page fault
    {
        thread_create(eater, 0);
        eater(0);
        while (1);
    }
    if (mode == 'b') // big: says when it has its memory, then another program runs out
    {
        fill(BIG, 7);
        int fd = open(FILE_NAME);
        check(write(fd, "r", 1) == 1, "write");
        close(fd);
        thread_create(spinner, 0);
        spinner(0);
    }
    if (mode == 'k') // keeper: holds memory while others are killed
    {
        int* heap = fill(HELD, 1000);
        for (int i = 0; i < ROUNDS; i++) verify(heap, HELD, 1000);
        return failures;
    }
    return 7;
}

static void expect(const char* commandLine, int expected, const char* what)
{
    int status = -1;
    int pid = create_process(commandLine);
    check(pid >= 0 && join_process(pid, &status) == 1 && status == expected, what);
}

int main(int argc, char** argv)
{
    if (argc > 1) return child(argv[1][0]);

    int* heap = fill(HELD, 100);
    create(FILE_NAME, 16);

    int keeper = create_process(PROGRAM "keeper");
    expect(PROGRAM "hog", KILLED, "the hog");
    verify(heap, HELD, 100);
    int status = -1;
    check(keeper >= 0 && join_process(keeper, &status) == 1 && status == 0, "the other program");

    expect(PROGRAM "hog", KILLED, "the hog again");

    // this time the victim is not the program that asks for memory
    int big = create_process(PROGRAM "big");
    int fd = open(FILE_NAME);
    char ready = 0;
    while (big >= 0 && ready != 'r')
    {
        seek(fd, 0, SEEK_SET);
        read(fd, &ready, 1);
    }
    close(fd);
    int* more = fill(MORE, 5000);
    status = -1;
    check(join_process(big, &status) == 1 && status == KILLED, "the big program");
    verify(more, MORE, 5000);
    verify(heap, HELD, 100);

    expect(PROGRAM "exit", 7, "a program after all of it");

    if (failures != 0) return 1;
    putstr("[Main] SUCCESS: running out of memory killed only the biggest program.\n");
    return 0;
}
