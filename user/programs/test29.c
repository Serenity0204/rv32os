// Condition variable, semaphore, rwlock and barrier: every one is checked against what it promises.
#include "stdio.h"
#include "sync.h"
#include "syscall.h"

#define THREADS 4
#define SLOTS 3
#define ITEMS 300
#define READS 100
#define ROUNDS 100

static int failures = 0;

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

static int add(int* counter, int n)
{
    return __atomic_add_fetch(counter, n, __ATOMIC_SEQ_CST);
}

static int count(int* counter)
{
    return __atomic_load_n(counter, __ATOMIC_SEQ_CST);
}

static void run(void (*first)(void*), void (*second)(void*))
{
    int tids[THREADS];
    for (int i = 0; i < THREADS; i++) tids[i] = thread_create(i < THREADS / 2 ? first : second, (void*)i);
    for (int i = 0; i < THREADS; i++)
    {
        check(tids[i] >= 0, "thread_create");
        thread_join(tids[i]);
    }
}

// bounded buffer: two producers, two consumers
static mtx_t bufferLock;
static cond_t notFull, notEmpty;
static int buffer[SLOTS];
static int used = 0, head = 0, taken = 0;
static char seen[2 * ITEMS];

static void producer(void* arg)
{
    int first = (int)arg * ITEMS;
    for (int i = 0; i < ITEMS; i++)
    {
        mtx_lock(&bufferLock);
        while (used == SLOTS) cond_wait(&notFull, &bufferLock);
        buffer[(head + used) % SLOTS] = first + i;
        used++;
        cond_signal(&notEmpty);
        mtx_unlock(&bufferLock);
    }
}

static void consumer(void* arg)
{
    (void)arg;
    while (1)
    {
        mtx_lock(&bufferLock);
        while (used == 0 && taken < 2 * ITEMS) cond_wait(&notEmpty, &bufferLock);
        if (used == 0)
        {
            mtx_unlock(&bufferLock);
            return;
        }
        check(used > 0 && used <= SLOTS, "buffer bounds");
        int item = buffer[head];
        head = (head + 1) % SLOTS;
        used--;
        check(!seen[item], "an item taken twice");
        seen[item] = 1;
        // the last one releases the other consumer
        if (++taken == 2 * ITEMS) cond_broadcast(&notEmpty);
        cond_signal(&notFull);
        mtx_unlock(&bufferLock);
    }
}

// semaphore: at most two inside, then two threads that take turns
static sem_t room, ping, pong;
static int inside = 0, most = 0, turn = 0;

static void visitor(void* arg)
{
    (void)arg;
    for (int i = 0; i < 10; i++)
    {
        sem_wait(&room);
        int now = add(&inside, 1);
        check(now <= 2, "semaphore let too many in");
        if (now > count(&most)) __atomic_store_n(&most, now, __ATOMIC_SEQ_CST);
        delay(2000);
        add(&inside, -1);
        sem_post(&room);
    }
}

static void pinger(void* arg)
{
    int me = (int)arg;
    for (int i = 0; i < 100; i++)
    {
        sem_wait(me ? &pong : &ping);
        check(turn == 2 * i + me, "semaphore turns");
        turn++;
        sem_post(me ? &ping : &pong);
    }
}

// rwlock
static rwlock_t rw;
static int readersIn = 0, writersIn = 0, writerDone = 0;
static int left = 0, right = 0;

// all four hold the lock at once or none of them gets past the loop
static void meetingReader(void* arg)
{
    (void)arg;
    rwlock_read_lock(&rw);
    add(&readersIn, 1);
    while (count(&readersIn) < THREADS);
    rwlock_unlock(&rw);
}

static void writer(void* arg)
{
    (void)arg;
    for (int i = 0; i < 20; i++)
    {
        rwlock_write_lock(&rw);
        check(add(&writersIn, 1) == 1 && count(&readersIn) == 0, "writer not alone");
        left++;
        delay(1000);
        right++;
        add(&writersIn, -1);
        rwlock_unlock(&rw);
    }
    add(&writerDone, 1);
}

static void lateReader(void* arg)
{
    (void)arg;
    rwlock_read_lock(&rw);
    check(count(&writerDone) == 1, "a new reader passed a waiting writer");
    rwlock_unlock(&rw);
}

static void oneWrite(void* arg)
{
    (void)arg;
    rwlock_write_lock(&rw);
    add(&writerDone, 1);
    rwlock_unlock(&rw);
}

static void waitingWriter(void)
{
    rwlock_read_lock(&rw);
    int w = thread_create(oneWrite, 0);
    while (__atomic_load_n(&rw.writersWaiting, __ATOMIC_SEQ_CST) == 0);
    int r = thread_create(lateReader, 0);
    delay(20000);
    check(count(&writerDone) == 0, "writer got in while it was read");
    rwlock_unlock(&rw);
    thread_join(w);
    thread_join(r);
    writerDone = 0;
}

// reads until both writers are done
static void reader(void* arg)
{
    (void)arg;
    for (int i = 0; i < READS && count(&writerDone) < 2; i++)
    {
        rwlock_read_lock(&rw);
        add(&readersIn, 1);
        check(count(&writersIn) == 0 && left == right, "reader saw a writer");
        delay(1000);
        add(&readersIn, -1);
        rwlock_unlock(&rw);
    }
}

// barrier
static barrier_t barrier;
static int reached[THREADS];
static int serials = 0;

static void stepper(void* arg)
{
    int me = (int)arg;
    for (int round = 1; round <= ROUNDS; round++)
    {
        reached[me] = round;
        if (barrier_wait(&barrier)) add(&serials, 1);
        for (int i = 0; i < THREADS; i++) check(reached[i] == round || reached[i] == round + 1, "barrier let one through early");
        // nobody may pass the next round before this thread checked
        if (barrier_wait(&barrier)) add(&serials, 1);
    }
}

int main()
{
    run(producer, consumer);
    int all = 1;
    for (int i = 0; i < 2 * ITEMS; i++) all &= seen[i];
    check(all && taken == 2 * ITEMS && used == 0, "every item arrived");
    check(cond_wait(&notFull, &bufferLock) == -1, "cond_wait without the mutex");

    sem_init(&room, 2);
    run(visitor, visitor);
    check(most == 2, "semaphore let two in");
    check(sem_trywait(&room) == 0 && sem_trywait(&room) == 0 && sem_trywait(&room) == -1, "sem_trywait");
    sem_init(&ping, 1);
    sem_init(&pong, 0);
    int a = thread_create(pinger, (void*)0);
    int b = thread_create(pinger, (void*)1);
    thread_join(a);
    thread_join(b);
    check(turn == 200, "semaphore turns ended");

    check(rwlock_unlock(&rw) == -1, "unlock of a free rwlock");
    run(meetingReader, meetingReader);
    readersIn = 0;
    waitingWriter();
    run(writer, reader);
    check(left == 40 && right == 40, "writes");

    barrier_init(&barrier, THREADS);
    run(stepper, stepper);
    check(serials == 2 * ROUNDS, "one serial thread per round");

    if (failures != 0) return 1;
    putstr("[Main] SUCCESS: synchronisation library.\n");
    return 0;
}
