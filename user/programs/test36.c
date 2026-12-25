// shared memory: counting and passing data between processes, limits, and objects that go away with their last user.
// ram: 8
#include "stdio.h"
#include "stdlib.h"
#include "sync.h"
#include "syscall.h"

#define PROGRAM "programs/test36.elf "
#define FILE_NAME "test36.txt"
#define KILLED 137
#define PAGE 4096
#define MB (1024 * 1024)
#define MAX_OBJECTS 16
#define SHM_BASE 0x04000000
#define COUNTS 1000
#define ITEMS 500
#define SLOTS 8
#define DATA_PAGES 32
#define DATA (DATA_PAGES * PAGE)
#define HOG (5 * MB) // more than the frame pool
#define RACE (64 * PAGE)
#define ROUNDS 12
// nearly all that shared memory may take of the default RAM
#define HELD (MB - 4 * PAGE)

typedef struct
{
    sem_t lock;
    int count;
    int* self;
} Counter;

typedef struct
{
    sem_t empty;
    sem_t full;
    int items[SLOTS];
} Ring;

static int failures = 0;

static void check(int ok, const char* what)
{
    if (ok) return;
    putstr("[Main] FAILURE: ");
    putstr(what);
    putstr("\n");
    failures++;
}

static void countUp(void)
{
    Counter* counter = shm_map("counter", sizeof(Counter));
    check(counter != NULL && counter->self == &counter->count, "one address in every process");
    for (int i = 0; counter != NULL && i < COUNTS; i++)
    {
        sem_wait(&counter->lock);
        int value = counter->count;
        if (i % 100 == 0) yield();
        counter->count = value + 1;
        sem_post(&counter->lock);
    }
}

static void produce(void)
{
    Ring* ring = shm_map("ring", sizeof(Ring));
    for (int i = 0; i < ITEMS; i++)
    {
        sem_wait(&ring->empty);
        ring->items[i % SLOTS] = i * 3;
        sem_post(&ring->full);
    }
}

static unsigned char pattern(int i)
{
    return (unsigned char)(i * 7 + i / PAGE);
}

// what a child does is chosen by its argument
static int child(const char* mode)
{
    switch (mode[0])
    {
    case 'c': // count
        countUp();
        break;
    case 'p': // produce
        produce();
        break;
    case 'h': // hog: fills more than the frame pool
    {
        int* heap = sbrk(HOG);
        if ((int)heap == -1) return 1;
        for (int i = 0; i < HOG / PAGE; i++) heap[i * (PAGE / 4)] = i;
        for (int i = 0; i < HOG / PAGE; i++)
            if (heap[i * (PAGE / 4)] != i) return 2;
        break;
    }
    case 'r': // race: both create the same object
    {
        int* words = shm_map("race", RACE);
        if (words == NULL) return 1;
        __atomic_add_fetch(&words[0], 1, __ATOMIC_SEQ_CST);
        // bounded: with two objects the other one never shows up
        for (int i = 0; __atomic_load_n(&words[0], __ATOMIC_SEQ_CST) < 2; i++)
        {
            if (i == 100000) return 2;
            yield();
        }
        break;
    }
    case 'u': // user of an object, to be ended: k is killed, e exits, x crashes, none unmaps
    {
        char name[] = "big0";
        name[3] += mode[2] - 'a';
        char* big = shm_map(name, HELD);
        int* flag = shm_map("flag", 4);
        if (big == NULL || flag == NULL) return 1;
        big[HELD - 1] = 1;
        if (mode[1] == 'e') return 0;
        if (mode[1] == 'x') *(volatile int*)0 = 1;
        __atomic_store_n(flag, 1, __ATOMIC_SEQ_CST);
        while (1) yield();
    }
    case 'f': // fault: access after unmap
    {
        volatile int* gone = shm_map("gone", PAGE);
        *gone = 1;
        if (shm_unmap((void*)gone) != 0) return 1;
        *gone = 2;
        putstr("[Child] FAILURE: wrote after shm_unmap\n");
        break;
    }
    case 'n': // not inherited: the parent has something in the first slot
        *(volatile int*)SHM_BASE = 2;
        putstr("[Child] FAILURE: inherited a mapping\n");
        break;
    }
    return 0;
}

static int join(int pid)
{
    int status = -1;
    if (pid < 0 || join_process(pid, &status) != 1) return -1;
    return status;
}

static void counting(void)
{
    Counter* counter = shm_map("counter", sizeof(Counter));
    check(counter != NULL && counter->count == 0, "a new object is zero");
    sem_init(&counter->lock, 1);
    counter->self = &counter->count;
    int first = create_process(PROGRAM "count");
    int second = create_process(PROGRAM "count");
    countUp();
    check(join(first) == 0 && join(second) == 0, "counting children");
    check(counter->count == 3 * COUNTS, "no count was lost");
    check(shm_unmap(counter) == 0, "unmap the counter");
}

static void producing(void)
{
    Ring* ring = shm_map("ring", sizeof(Ring));
    sem_init(&ring->empty, SLOTS);
    sem_init(&ring->full, 0);
    int pid = create_process(PROGRAM "produce");
    int ok = 1;
    for (int i = 0; i < ITEMS; i++)
    {
        sem_wait(&ring->full);
        ok &= ring->items[i % SLOTS] == i * 3;
        sem_post(&ring->empty);
    }
    check(ok && join(pid) == 0, "producer and consumer");
    check(shm_unmap(ring) == 0, "unmap the ring");
}

// a file read straight into shared memory, which then stays while another process swaps
static void swapping(void)
{
    char* data = shm_map("data", DATA);
    create(FILE_NAME, DATA);
    int fd = open(FILE_NAME);
    check(data != NULL && fd >= 0, "map and open");
    for (int i = 0; i < DATA; i++) data[i] = pattern(i);
    check(write(fd, data, DATA) == DATA && seek(fd, 0, SEEK_SET) == 0, "write the file from shared memory");
    for (int i = 0; i < DATA; i++) data[i] = 0;
    check(read(fd, data, DATA) == DATA, "read the file into shared memory");
    close(fd);

    check(join(create_process(PROGRAM "hog")) == 0, "the process that swaps");
    int ok = 1;
    for (int i = 0; i < DATA; i++) ok &= (unsigned char)data[i] == pattern(i);
    check(ok, "the content is still there");
    check(shm_unmap(data) == 0, "unmap the data");
}

static void limits(void)
{
    char* first = shm_map("a", 1);
    check(first == (char*)SHM_BASE && shm_map("a", PAGE) == first, "the same size in pages");
    check(shm_map("a", PAGE + 1) == NULL && shm_map("b", 0) == NULL && shm_map("b", MB + 1) == NULL, "bad sizes");
    check(join(create_process(PROGRAM "nothing inherited")) != 0, "a child inherits no mapping");
    check(*first == 0, "the child wrote nothing");
    *first = 5;
    check(shm_unmap(first + PAGE) == -1 && shm_unmap(first + 1) == -1 && shm_unmap(&failures) == -1, "unmap of a bad address");
    check(shm_unmap(first) == 0 && shm_unmap(first) == -1, "unmap once");
    first = shm_map("a", 2 * PAGE);
    check(first != NULL && *first == 0, "created again, zeroed and with another size");
    shm_unmap(first);

    char name[] = "n0";
    void* objects[MAX_OBJECTS];
    for (int i = 0; i < MAX_OBJECTS; i++)
    {
        name[1] = 'a' + i;
        objects[i] = shm_map(name, PAGE);
        check(objects[i] != NULL, "16 objects");
    }
    check(shm_map("one more", PAGE) == NULL, "no 17th object");
    for (int i = 0; i < MAX_OBJECTS; i++) check(shm_unmap(objects[i]) == 0, "unmap them");

    int count = 0;
    while (count < MAX_OBJECTS)
    {
        name[1] = 'a' + count;
        objects[count] = shm_map(name, MB);
        if (objects[count] == NULL) break;
        count++;
    }
    check(count >= 1 && count < MAX_OBJECTS, "a limit on the frames");
    for (int i = 0; i < count; i++) shm_unmap(objects[i]);
}

// with the objects of ended users still there, the limit would be hit in a few rounds
static void ending(void)
{
    char mode[] = PROGRAM "uka";
    int length = 0;
    while (mode[length]) length++;
    for (int i = 0; i < ROUNDS; i++)
    {
        int* flag = shm_map("flag", 4);
        *flag = 0;
        mode[length - 2] = "kex"[i % 3];
        mode[length - 1] = 'a' + i;
        int pid = create_process(mode);
        if (i % 3 == 0)
        {
            while (__atomic_load_n(flag, __ATOMIC_SEQ_CST) == 0) yield();
            check(kill(pid, SIGKILL) == 0 && join(pid) == KILLED, "kill a user");
        }
        else if (i % 3 == 1) check(join(pid) == 0, "a user that exits");
        else check(join(pid) != 0, "a user that crashes");
        shm_unmap(flag);
    }
    char* big = shm_map("last", HELD);
    check(big != NULL, "their objects are gone");
    shm_unmap(big);
}

int main(int argc, char** argv)
{
    if (argc > 1) return child(argv[1]);

    counting();
    producing();
    swapping();
    limits();
    ending();

    int first = create_process(PROGRAM "race");
    int second = create_process(PROGRAM "race");
    check(join(first) == 0 && join(second) == 0, "two that create at once get one object");

    check(join(create_process(PROGRAM "fault")) != 0, "an access after shm_unmap ends the process");

    if (failures != 0) return 1;
    putstr("[Main] SUCCESS: shared memory.\n");
    return 0;
}
