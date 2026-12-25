// The disk is asynchronous: another thread runs while one waits for it. Then threads and processes
// read and write files of their own while their memory goes through swap.
// ram: 8
#include "stdio.h"
#include "stdlib.h"
#include "syscall.h"

#define PROGRAM "programs/test32.elf "
#define PAGE 4096
#define BLOCKS 8
#define SIZE (BLOCKS * PAGE)
#define ROUNDS 4
#define THREADS 3
#define CHILDREN 2
#define HEAP (1536 * 1024) // with the children's, more than the frame pool

static char buffer[SIZE];
static int stop = 0;
static int seen = 0;
static int failures = 0;

static void check(int ok, const char* what)
{
    if (ok) return;
    putstr("[Main] FAILURE: ");
    putstr(what);
    putstr("\n");
    __atomic_add_fetch(&failures, 1, __ATOMIC_SEQ_CST);
}

// counts the times it finds one read() half done: the first block is there, the last is not
static void watcher(void* arg)
{
    (void)arg;
    volatile char* data = buffer;
    while (!__atomic_load_n(&stop, __ATOMIC_SEQ_CST))
    {
        if (data[0] == 'x' && data[SIZE - 1] == 0) seen++;
    }
}

static void overlap(void)
{
    create("test32.bin", SIZE);
    int fd = open("test32.bin");
    for (int i = 0; i < SIZE; i++) buffer[i] = 'x';
    check(write(fd, buffer, SIZE) == SIZE, "write");

    int tid = thread_create(watcher, 0);
    for (int round = 0; round < ROUNDS; round++)
    {
        for (volatile char* p = buffer; p < buffer + SIZE; p++) *p = 0;
        seek(fd, 0, SEEK_SET);
        check(read(fd, buffer, SIZE) == SIZE, "read");
    }
    __atomic_store_n(&stop, 1, __ATOMIC_SEQ_CST);
    thread_join(tid);
    close(fd);
    check(seen > 0, "nothing ran while the disk was busy");
}

// writes a file of its own block by block and reads it back
static void filer(void* arg)
{
    int id = (int)arg;
    char name[] = "test32_0.bin";
    name[7] = (char)('0' + id);
    create(name, SIZE);
    int fd = open(name);
    check(fd >= 0, "open");
    char* data = malloc(PAGE);
    for (int round = 0; round < ROUNDS; round++)
    {
        seek(fd, 0, SEEK_SET);
        for (int block = 0; block < BLOCKS; block++)
        {
            for (int i = 0; i < PAGE; i++) data[i] = (char)(id * 31 + block * 7 + round + i);
            check(write(fd, data, PAGE) == PAGE, "write a block");
        }
        seek(fd, 0, SEEK_SET);
        for (int block = 0; block < BLOCKS; block++)
        {
            check(read(fd, data, PAGE) == PAGE, "read a block");
            for (int i = 0; i < PAGE; i++)
            {
                if (data[i] == (char)(id * 31 + block * 7 + round + i)) continue;
                check(0, "file content");
                break;
            }
        }
    }
    free(data);
    close(fd);
}

static void swapper(int id)
{
    int* heap = sbrk(HEAP);
    check((int)heap != -1, "sbrk");
    int words = PAGE / (int)sizeof(int);
    for (int round = 0; round < 2; round++)
    {
        for (int page = 0; page < HEAP / PAGE; page++)
        {
            int* p = heap + page * words;
            if (round > 0) check(p[0] == id + page && p[words - 1] == id + page, "swapped data");
            p[0] = id + page;
            p[words - 1] = id + page;
        }
    }
}

int main(int argc, char** argv)
{
    if (argc > 1)
    {
        int id = argv[1][0] - '0';
        swapper(id * 1000);
        filer((void*)id);
        return failures;
    }

    overlap();

    int children[CHILDREN];
    children[0] = create_process(PROGRAM "3");
    children[1] = create_process(PROGRAM "4");
    int tids[THREADS];
    for (int i = 0; i < THREADS; i++) tids[i] = thread_create(filer, (void*)i);
    swapper(5000);
    for (int i = 0; i < THREADS; i++) check(tids[i] >= 0 && thread_join(tids[i]) == 0, "join thread");
    for (int i = 0; i < CHILDREN; i++)
    {
        int status = -1;
        check(children[i] >= 0 && join_process(children[i], &status) == 1 && status == 0, "child");
    }

    if (failures == 0) putstr("[Main] SUCCESS: the disk works while others run.\n");
    return failures;
}
