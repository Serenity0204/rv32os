// signals: handlers, default actions, blocked calls that start again after a handler, fork and exec.
#include "stdio.h"
#include "stdlib.h"
#include "sync.h"
#include "syscall.h"
#include "sysdef.h"

#define SELF "programs/test41.elf"
#define PAGE 4096
#define KILLED 137
#define ROUNDS 50
#define WORK 3000
#define SHOTS 200
// above every thread stack but the main one
#define MAIN_STACK 0x03000000

static int failures = 0;
static volatile int handled = 0;
static volatile int counts[32];
static volatile int lastSignal = 0;
static char order[8];

static void check(int ok, const char* what)
{
    if (ok) return;
    putstr("[Main] FAILURE: ");
    putstr(what);
    putstr("\n");
    failures++;
}

// the exit code of a child, -1 when there is none
static int join(int pid)
{
    int status = -1;
    if (pid <= 0 || join_process(pid, &status) != 1) return -1;
    return status;
}

// only the child returns from a fork with 0, and it ends in body
static void inChild(void (*body)(void), int expected, const char* what)
{
    int pid = fork();
    if (pid == 0)
    {
        failures = 0;
        body();
        exit(failures);
    }
    check(join(pid) == expected, what);
}

static void count(int signum)
{
    lastSignal = signum;
    counts[signum]++;
    handled++;
}

// signals the main thread while it sits in a call, and returns once the handler has run
static void poke(void)
{
    sleep_ms(20);
    int before = handled;
    check(kill(getpid(), SIGUSR1) == 0, "kill from a thread");
    while (handled == before) yield();
    // the call starts again
    sleep_ms(10);
}

// ---------------------------------------------------------------- registers

int registersSurvive(void);
volatile int registersDone = 0;

// every register but x0, sp and tp holds its own value, checked in place until registersDone: 1 if all kept it
asm(".text\n"
    ".global registersSurvive\n"
    "registersSurvive:\n"
    "    addi sp, sp, -64\n"
    "    sw ra, 0(sp)\n"
    "    sw gp, 4(sp)\n"
    "    .irp n, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11\n"
    "    sw s\\n, (8 + 4 * \\n)(sp)\n"
    "    .endr\n"
    "    .irp n, 1, 3, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31\n"
    "    li x\\n, 0x500 + \\n\n"
    "    .endr\n"
    "1:\n"
    "    .irp n, 1, 3, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31\n"
    "    addi x\\n, x\\n, -(0x500 + \\n)\n"
    "    bnez x\\n, 2f\n"
    "    addi x\\n, x\\n, 0x500 + \\n\n"
    "    .endr\n"
    "    lui t6, %hi(registersDone)\n"
    "    lw t6, %lo(registersDone)(t6)\n"
    "    bnez t6, 3f\n"
    "    li t6, 0x500 + 31\n"
    "    j 1b\n"
    "2:\n"
    "    li a0, 0\n"
    "    j 4f\n"
    "3:\n"
    "    li a0, 1\n"
    "4:\n"
    "    lw ra, 0(sp)\n"
    "    lw gp, 4(sp)\n"
    "    .irp n, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11\n"
    "    lw s\\n, (8 + 4 * \\n)(sp)\n"
    "    .endr\n"
    "    addi sp, sp, 64\n"
    "    ret\n");

static int sender;

static void clobber(int signum)
{
    int aligned;
    asm volatile("andi %0, sp, 15" : "=r"(aligned));
    check(aligned == 0, "the stack of a handler is aligned");
    asm volatile(".irp n, 0, 1, 2, 3, 4, 5, 6\n li t\\n, -1\n .endr\n .irp n, 0, 1, 2, 3, 4, 5, 6, 7\n li a\\n, -1\n .endr" ::: "t0", "t1", "t2", "t3", "t4", "t5", "t6", "a0", "a1", "a2", "a3", "a4", "a5", "a6", "a7", "memory");
    count(signum);
    if (handled == ROUNDS)
    {
        kill(sender, SIGKILL);
        registersDone = 1;
    }
}

static void registers(void)
{
    signal(SIGUSR2, clobber);
    int parent = getpid();
    sender = fork();
    if (sender == 0)
    {
        while (kill(parent, SIGUSR2) == 0) sleep_ms(1);
        exit(1);
    }
    check(registersSurvive() == 1, "the registers of the interrupted code");
    check(handled >= ROUNDS && lastSignal == SIGUSR2, "the signal number");
    check(join(sender) == KILLED, "the sender");
}

// ---------------------------------------------------------------- the calls

static int data = 0;

static void arguments(void)
{
    int pid = getpid();
    check(signal(SIGUSR1, count) == SIG_DFL, "the first handler replaces SIG_DFL");
    check(signal(SIGUSR1, clobber) == count, "signal returns the old handler");
    check(signal(SIGUSR1, SIG_IGN) == clobber && signal(SIGUSR1, SIG_DFL) == SIG_IGN, "SIG_IGN and SIG_DFL");

    check(signal(0, count) == SIG_ERR && signal(32, count) == SIG_ERR && signal(-1, count) == SIG_ERR, "a bad signal number");
    check(signal(SIGKILL, count) == SIG_ERR && signal(SIGKILL, SIG_IGN) == SIG_ERR, "SIGKILL cannot be caught");
    check(signal(SIGTERM, (sighandler_t)&data) == SIG_ERR, "a handler in the data");
    check(syscall(SYS_SIGNAL, SIGTERM, (int)count, (int)&data) == -1, "a trampoline in the data");
    check(signal(SIGTERM, SIG_DFL) == SIG_DFL, "a refused call changes nothing");

    check(kill(pid, 0) == -1 && kill(pid, 32) == -1 && kill(pid, -1) == -1, "kill with a bad signal number");
    check(kill(-1, SIGUSR1) == -1 && kill(99, SIGUSR1) == -1 && kill(7, SIGUSR1) == -1, "kill of a bad pid");
    check(syscall(SYS_SIGRETURN) == -1, "sigreturn outside a handler");
}

static void toSelf(void)
{
    signal(SIGUSR1, count);
    signal(31, count);
    for (int i = 1; i <= ROUNDS; i++)
    {
        check(kill(getpid(), SIGUSR1) == 0 && handled == 2 * i - 1 && lastSignal == SIGUSR1, "the handler ran when kill returns");
        check(kill(getpid(), 31) == 0 && handled == 2 * i && lastSignal == 31, "signal 31");
    }
    signal(SIGUSR1, SIG_IGN);
    check(kill(getpid(), SIGUSR1) == 0 && handled == 2 * ROUNDS, "an ignored signal");
}

static void defaults(void)
{
    static const int signums[] = {1, SIGINT, SIGUSR1, SIGUSR2, SIGTERM, 31};
    for (int i = 0; i < 6; i++)
    {
        int pid = fork();
        if (pid == 0)
            while (1) yield();
        check(kill(pid, signums[i]) == 0 && join(pid) == 128 + signums[i], "the default action");
    }

    int pid = fork();
    if (pid == 0)
    {
        kill(getpid(), SIGTERM);
        exit(1);
    }
    check(join(pid) == 128 + SIGTERM, "the default action on itself");

    // handlers and SIG_IGN for everything else do not help against SIGKILL
    pid = fork();
    if (pid == 0)
    {
        for (int i = 1; i < 32; i++) signal(i, i % 2 ? count : SIG_IGN);
        while (1) yield();
    }
    sleep_ms(10);
    check(kill(pid, SIGKILL) == 0 && join(pid) == KILLED, "SIGKILL");
}

// ---------------------------------------------------------------- blocked calls

static int fds[2];
static mtx_t mutex;
static cond_t cond;
static volatile int ready = 0;
static int worker;

static void writer(void* arg)
{
    (void)arg;
    poke();
    write(fds[1], "x", 1);
}

static void blockedRead(void)
{
    check(pipe(fds) == 0, "a pipe");
    int tid = thread_create(writer, 0);
    char c = 0;
    check(read(fds[0], &c, 1) == 1 && c == 'x' && handled == 1, "a read starts again");
    thread_join(tid);
}

static char buffer[2 * PAGE];

static void drainer(void* arg)
{
    poke();
    static char sink[PAGE];
    int total = (int)arg, n;
    while (total > 0 && (n = read(fds[0], sink, PAGE)) > 0)
    {
        for (int i = 0; i < n; i++) check(sink[i] == 'w', "the data of the pipe");
        total -= n;
    }
}

static void blockedWrite(void)
{
    check(pipe(fds) == 0, "a pipe");
    for (int i = 0; i < 2 * PAGE; i++) buffer[i] = 'w';
    check(write(fds[1], buffer, PAGE) == PAGE, "fill the pipe");
    int tid = thread_create(drainer, (void*)(2 * PAGE));
    check(write(fds[1], buffer, PAGE) == PAGE && handled == 1, "a write to a full pipe starts again");
    thread_join(tid);

    // the first piece is in when the signal comes: not written twice
    tid = thread_create(drainer, (void*)PAGE);
    check(write(fds[1], buffer, 2 * PAGE) == PAGE && handled == 2, "a write that is cut short");
    thread_join(tid);
    close(fds[1]);
    char c;
    check(read(fds[0], &c, 1) == 0, "nothing more in the pipe");
}

static void waitForByte(void* arg)
{
    (void)arg;
    char c;
    read(fds[0], &c, 1);
    ready = 1;
    thread_exit(42);
}

static void secondJoiner(void* arg)
{
    (void)arg;
    sleep_ms(10);
    check(thread_join(worker) == -1, "a thread that is being joined");
    writer(0);
}

static void blockedJoin(void)
{
    check(pipe(fds) == 0, "a pipe");
    worker = thread_create(waitForByte, 0);
    int tid = thread_create(secondJoiner, 0);
    check(thread_join(worker) == 42 && handled == 1, "thread_join starts again");
    check(thread_join(worker) == -1, "joined only once");
    thread_join(tid);
}

// the joined thread ends while the handler runs
static void endWorker(int signum)
{
    count(signum);
    write(fds[1], "x", 1);
    while (!ready) yield();
    sleep_ms(20);
}

static void signaller(void* arg)
{
    (void)arg;
    poke();
}

static void joinEnded(void)
{
    check(pipe(fds) == 0, "a pipe");
    signal(SIGUSR1, endWorker);
    worker = thread_create(waitForByte, 0);
    int tid = thread_create(signaller, 0);
    check(thread_join(worker) == 42 && handled == 1, "the target ended during the handler");
    check(thread_join(worker) == -1, "joined only once");
    thread_join(tid);
}

static void blockedJoinProcess(void)
{
    check(pipe(fds) == 0, "a pipe");
    int pid = fork();
    if (pid == 0)
    {
        char c;
        read(fds[0], &c, 1);
        exit(5);
    }
    int tid = thread_create(writer, 0);
    int status = -1;
    check(join_process(pid, &status) == 1 && status == 5 && handled == 1, "join_process starts again");
    thread_join(tid);
}

static int word = 0;

static void futexWaker(void* arg)
{
    (void)arg;
    poke();
    // woken, so it sleeps again
    while (futex_wake(&word, 1) != 1) yield();
}

static void changeWord(int signum)
{
    count(signum);
    word = 1;
}

static void holder(void* arg)
{
    (void)arg;
    mtx_lock(&mutex);
    ready = 1;
    poke();
    mtx_unlock(&mutex);
}

static void condSetter(void* arg)
{
    (void)arg;
    poke();
    mtx_lock(&mutex);
    ready = 2;
    cond_signal(&cond);
    mtx_unlock(&mutex);
}

static void blockedFutex(void)
{
    int tid = thread_create(futexWaker, 0);
    check(futex_wait(&word, 0) == 0 && handled == 1, "futex_wait starts again");
    thread_join(tid);

    signal(SIGUSR1, changeWord);
    tid = thread_create(signaller, 0);
    check(futex_wait(&word, 0) == -1 && handled == 2, "futex_wait compares again");
    thread_join(tid);

    signal(SIGUSR1, count);
    tid = thread_create(holder, 0);
    while (!ready) yield();
    check(mtx_lock(&mutex) == 0 && handled == 3, "a mutex");
    thread_join(tid);

    tid = thread_create(condSetter, 0);
    while (ready != 2) check(cond_wait(&cond, &mutex) == 0, "cond_wait");
    check(handled == 4, "a condition variable");
    mtx_unlock(&mutex);
    thread_join(tid);
}

static void blockedSleep(void)
{
    int tid = thread_create(signaller, 0);
    unsigned int start = time_ms();
    sleep_ms(60000);
    check(time_ms() - start < 30000 && handled == 1, "a signal ends sleep_ms");
    thread_join(tid);
}

static void blocked(void)
{
    signal(SIGUSR1, count);
    inChild(blockedRead, 0, "a child in read");
    inChild(blockedWrite, 0, "a child in write");
    inChild(blockedJoin, 0, "a child in thread_join");
    inChild(joinEnded, 0, "a child whose joined thread ends");
    inChild(blockedJoinProcess, 0, "a child in join_process");
    inChild(blockedFutex, 0, "a child in futex_wait");
    inChild(blockedSleep, 0, "a child in sleep_ms");
}

// ---------------------------------------------------------------- while a handler runs

static volatile int depth = 0;

static void ordered(int signum)
{
    check(depth == 0, "handlers do not nest");
    depth = 1;
    if (handled < 7) order[handled] = (char)signum;
    count(signum);
    if (handled == 1)
    {
        kill(getpid(), SIGUSR2);
        kill(getpid(), SIGTERM);
        kill(getpid(), SIGUSR1);
        kill(getpid(), SIGINT);
        kill(getpid(), SIGINT);
        check(handled == 1, "nothing runs during a handler");
    }
    depth = 0;
}

static void slow(int signum)
{
    unsigned int start = time_ms();
    sleep_ms(60);
    check(time_ms() - start >= 60, "a signal does not cut a sleep in a handler short");
    count(signum);
}

static void sendSecond(void* arg)
{
    (void)arg;
    kill(getpid(), SIGUSR1);
    sleep_ms(20);
    kill(getpid(), SIGUSR2);
}

static void during(void)
{
    static const int signums[] = {SIGINT, SIGUSR1, SIGUSR2, SIGTERM};
    for (int i = 0; i < 4; i++) signal(signums[i], ordered);
    kill(getpid(), SIGUSR1);
    // the pending ones are a set, the lowest first
    check(handled == 5 && order[0] == SIGUSR1 && order[1] == SIGINT && order[2] == SIGUSR1 && order[3] == SIGUSR2 && order[4] == SIGTERM, "the pending signals");

    signal(SIGUSR1, slow);
    signal(SIGUSR2, count);
    int tid = thread_create(sendSecond, 0);
    while (handled < 7) yield();
    check(lastSignal == SIGUSR2, "the signal sent during a handler");
    thread_join(tid);
}

// ---------------------------------------------------------------- fork and exec

static int forked = -1;

static void forking(int signum)
{
    count(signum);
    forked = fork();
    if (forked == 0)
    {
        // still in the handler
        kill(getpid(), SIGUSR2);
        check(counts[SIGUSR2] == 0, "the child of a handler is in it too");
    }
}

static void executing(int signum)
{
    (void)signum;
    exec(SELF " exec");
    exit(1);
}

static void inherited(void)
{
    signal(SIGUSR1, count);
    signal(SIGUSR2, SIG_IGN);
    int pid = fork();
    if (pid == 0)
    {
        check(kill(getpid(), SIGUSR1) == 0 && handled == 1, "fork keeps the handler");
        check(kill(getpid(), SIGUSR2) == 0, "fork keeps SIG_IGN");
        check(signal(SIGUSR1, count) == count && signal(SIGUSR2, SIG_IGN) == SIG_IGN, "the dispositions of the child");
        exit(failures);
    }
    check(join(pid) == 0, "fork");

    pid = fork();
    if (pid == 0)
    {
        exec(SELF " exec");
        exit(1);
    }
    check(join(pid) == 0, "exec");

    signal(SIGTERM, executing);
    pid = fork();
    if (pid == 0)
    {
        kill(getpid(), SIGTERM);
        exit(1);
    }
    check(join(pid) == 0, "exec in a handler");

    signal(SIGUSR1, forking);
    signal(SIGUSR2, count);
    kill(getpid(), SIGUSR1);
    // both come here, each through its own sigreturn
    if (forked == 0)
    {
        check(handled == 2 && counts[SIGUSR2] == 1, "the child leaves the handler");
        exit(failures);
    }
    check(join(forked) == 0 && handled == 1, "fork in a handler");
}

// the new program of a child that ignored SIGUSR2 and had handlers for others
static int afterExec(void)
{
    check(signal(SIGUSR1, count) == SIG_DFL && signal(SIGTERM, count) == SIG_DFL, "exec resets the handlers");
    check(signal(SIGUSR2, SIG_IGN) == SIG_IGN, "exec keeps SIG_IGN");
    check(kill(getpid(), SIGUSR1) == 0 && handled == 1, "no handler is running after exec");
    return failures;
}

// ---------------------------------------------------------------- other threads

static volatile int onWorker = 0;
static int go[2];

static void where(int signum)
{
    int local = 0;
    if ((unsigned int)&local < MAIN_STACK) onWorker++;
    count(signum);
}

static void leave(int signum)
{
    (void)signum;
    // pending while this thread is in the handler, so another one gets it
    kill(getpid(), SIGUSR2);
    thread_exit(0);
}

static void survivor(void* arg)
{
    (void)arg;
    while (handled < 1) yield();
    write(go[1], "x", 1);
    char c;
    // the second one interrupts this read
    check(read(fds[0], &c, 1) == 1 && c == 'y', "a read in another thread");
    check(handled == 2 && onWorker == 2, "the handlers ran in the other thread");
    exit(failures);
}

static void mainEnds(void)
{
    signal(SIGUSR1, leave);
    signal(SIGUSR2, where);
    thread_create(survivor, 0);
    kill(getpid(), SIGUSR1);
    check(0, "the main thread has ended");
}

static void otherThreads(void)
{
    check(pipe(fds) == 0 && pipe(go) == 0, "pipes");
    int pid = fork();
    if (pid == 0)
    {
        failures = 0;
        mainEnds();
        exit(1);
    }
    char c;
    check(read(go[0], &c, 1) == 1, "the handover");
    sleep_ms(20);
    check(kill(pid, SIGUSR2) == 0, "a signal after the main thread ended");
    sleep_ms(20);
    write(fds[1], "y", 1);
    check(join(pid) == 0, "signals without a main thread");
}

// ---------------------------------------------------------------- output

static void printing(int signum)
{
    printf("[Handler] printf with signal %d\n", signum);
    write(STDOUT, "[Handler] write\n", 16);
    count(signum);
}

static void output(void)
{
    signal(SIGINT, printing);
    kill(getpid(), SIGINT);
    check(handled == 1, "a handler that prints");
}

// ---------------------------------------------------------------- many

static mtx_t counterLock;
static int lockedCounter = 0;
static int atomicCounter = 0;

static void add(int* counter)
{
    // lr and sc: a handler in between makes the sc fail
    int old = __atomic_load_n(counter, __ATOMIC_SEQ_CST);
    while (!__atomic_compare_exchange_n(counter, &old, old + 1, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST));
}

static void adding(int signum)
{
    add(&atomicCounter);
    count(signum);
}

static void work(void* arg)
{
    (void)arg;
    for (int i = 0; i < WORK; i++)
    {
        add(&atomicCounter);
        mtx_lock(&counterLock);
        lockedCounter++;
        mtx_unlock(&counterLock);
        if (i % 64 == 0) yield();
    }
}

static void many(void)
{
    static const int signums[] = {SIGINT, SIGUSR1, SIGUSR2};
    for (int i = 0; i < 3; i++) signal(signums[i], adding);

    int parent = getpid();
    int pids[3];
    int go2[2];
    check(pipe(go2) == 0, "a pipe");
    for (int i = 0; i < 3; i++)
    {
        pids[i] = fork();
        if (pids[i] == 0)
        {
            char c;
            read(go2[0], &c, 1);
            for (int j = 0; j < SHOTS; j++)
            {
                check(kill(parent, signums[j % 3]) == 0, "a shot");
                yield();
            }
            exit(failures);
        }
    }

    int tids[3];
    for (int i = 0; i < 3; i++) tids[i] = thread_create(work, 0);
    write(go2[1], "ggg", 3);
    work(0);
    for (int i = 0; i < 3; i++) check(thread_join(tids[i]) == 0, "join a worker");
    for (int i = 0; i < 3; i++) check(join(pids[i]) == 0, "join a sender");
    check(handled > 0, "signals arrived");
    check(lockedCounter == 4 * WORK, "the counter under the mutex");
    check(atomicCounter == 4 * WORK + handled, "the atomic counter");
}

// ---------------------------------------------------------------- console

static void announce(int signum)
{
    count(signum);
    putstr("[Console] handler\n");
}

// the runner types a line once the handler has run
static int console(void)
{
    signal(SIGUSR1, announce);
    int tid = thread_create(signaller, 0);
    char line[16] = {0};
    check(read(STDIN, line, sizeof(line) - 1) == 6 && line[0] == 'h' && line[4] == 'o', "the line");
    check(handled == 1, "the console read was interrupted");
    thread_join(tid);
    if (failures != 0) return 1;
    putstr("[Console] SUCCESS\n");
    return 0;
}

int main(int argc, char** argv)
{
    if (argc > 1) return argv[1][0] == 'c' ? console() : afterExec();

    inChild(arguments, 0, "arguments");
    inChild(toSelf, 0, "signals to itself");
    inChild(registers, 0, "registers");
    defaults();
    blocked();
    inChild(during, 0, "signals during a handler");
    inChild(inherited, 0, "fork and exec");
    otherThreads();
    inChild(output, 0, "output from a handler");
    inChild(many, 0, "many signals");

    if (failures != 0) return 1;
    putstr("[Main] SUCCESS: signals.\n");
    return 0;
}
