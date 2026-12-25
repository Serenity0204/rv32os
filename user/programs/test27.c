// kill(pid, SIGKILL): children in every kind of wait end with status 137 and give their pid slot back.
#include "stdio.h"
#include "syscall.h"

#define PROGRAM "programs/test27.elf "
#define FILE_NAME "test27.txt"
#define KILLED 137
// long enough for a child to reach its wait
#define SETTLE 100000
#define ROUNDS 100
// enough children with 9 page tables each to fill RAM if tables leaked
#define TABLE_ROUNDS 250

static mutex_t lock;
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

static void spinner(void* arg)
{
    (void)arg;
    while (1);
}

static void locker(void* arg)
{
    (void)arg;
    mutex_lock(&lock);
    mutex_unlock(&lock);
}

static void exiter(void* arg)
{
    (void)arg;
    delay(SETTLE / 4);
    exit(5);
}

// what a child does is chosen by its first argument, a pid in the second one is a single digit
static int child(char** argv)
{
    char mode = argv[1][0];
    if (mode == 'e') return 7; // exit
    if (mode == 't') // a page in every 4 MB of the heap and of the main stack, then exit
    {
        volatile char* heap = sbrk(16 << 20);
        for (int i = 0; i < 4; i++) heap[i << 22] = heap[(32 << 20) + (i << 22)] = 1;
        return 7;
    }
    if (mode == 's') spinner(0); // spin
    if (mode == 'r') // read: waits for input, at end of input keeps reading
    {
        char c;
        while (1) read(STDIN, &c, 1);
    }
    if (mode == 'j') thread_join(thread_create(spinner, 0)); // join
    if (mode == 'm') // mutex: five threads and the main thread behind them
    {
        lock = mutex_create();
        mutex_lock(&lock);
        int first = thread_create(locker, 0);
        for (int i = 1; i < 5; i++) thread_create(locker, 0);
        thread_join(first);
    }
    if (mode == 'u') // futex: nobody ever wakes it
    {
        int word = 0;
        futex_wait(&word, 0);
    }
    if (mode == 'w') join_process(argv[2][0] - '0', 0); // wait for another process
    if (mode == 'k') kill(argv[2][0] - '0', SIGKILL); // kill itself
    if (mode == 'f') // files: an open file and a second thread
    {
        if (open(FILE_NAME) < 0) return 1;
        thread_create(spinner, 0);
        spinner(0);
    }
    if (mode == 'g') // group exit while the other threads spin, join and lock
    {
        lock = mutex_create();
        mutex_lock(&lock);
        int first = thread_create(spinner, 0);
        thread_create(locker, 0);
        thread_create(exiter, 0);
        thread_join(first);
    }
    putstr("[Child] FAILURE: still running\n");
    return 1;
}

// runs a child that ends by itself and returns its status, -1 when it did not get the expected pid
static int run(const char* commandLine, int expected)
{
    int status = -1;
    int pid = create_process(commandLine);
    if (pid != expected || join_process(pid, &status) != 1) return -1;
    return status;
}

static void killAndJoin(int pid, const char* what)
{
    int status = -1;
    check(kill(pid, SIGKILL) == 0 && join_process(pid, &status) == 1 && status == KILLED, what);
}

// starts a child, lets it run for a while, kills it and expects its slot to be free again
static void killCase(const char* commandLine, int loops, const char* what)
{
    int pid = create_process(commandLine);
    check(pid == 1, what);
    delay(loops);
    killAndJoin(pid, what);
    check(run(PROGRAM "exit", pid) == 7, what);
}

int main(int argc, char** argv)
{
    if (argc > 1) return child(argv);

    create(FILE_NAME, 16);
    int fd = open(FILE_NAME);
    check(fd >= 0 && write(fd, "parent", 6) == 6, "open the file");

    check(kill(-1, SIGKILL) == -1 && kill(99, SIGKILL) == -1, "kill of a bad pid");

    killCase(PROGRAM "spin", SETTLE, "kill a spinning child");
    killCase(PROGRAM "read", SETTLE, "kill a child that reads the console");
    killCase(PROGRAM "join", SETTLE, "kill a child in thread_join");
    killCase(PROGRAM "mutex", SETTLE, "kill a child that waits for a mutex");
    killCase(PROGRAM "u", SETTLE, "kill a child that waits on a futex");
    killCase(PROGRAM "files", SETTLE, "kill a child with an open file");
    killCase(PROGRAM "spin", 0, "kill a child that was just created");
    killCase(PROGRAM "mutex", 0, "kill a mutex child that was just created");
    check(kill(1, SIGKILL) == -1, "kill of a finished pid");

    int target = create_process(PROGRAM "spin");
    int waiter = create_process(PROGRAM "wait 1");
    check(target == 1 && waiter == 2, "create the waiter");
    delay(SETTLE);
    killAndJoin(waiter, "kill a child in join_process");
    killAndJoin(target, "kill the process it waited for");
    check(run(PROGRAM "exit", 1) == 7, "slot after join_process");

    int status = -1;
    int pid = create_process(PROGRAM "kill 1");
    check(pid == 1 && join_process(pid, &status) == 1 && status == KILLED, "a child that kills itself");
    check(run(PROGRAM "exit", 1) == 7, "slot after killing itself");

    // the second kill finds the child still ending (0), unless it got to run and end in between (-1)
    int stillEnding = 0;
    for (int i = 0; i < 20; i++)
    {
        pid = create_process(PROGRAM "spin");
        delay(i * SETTLE / 100);
        int first = kill(pid, SIGKILL);
        int second = kill(pid, SIGKILL);
        if (second == 0) stillEnding++;
        status = -1;
        check(first == 0 && (second == 0 || second == -1) && join_process(pid, &status) == 1 && status == KILLED, "kill twice");
    }
    check(stillEnding > 0, "kill of an ending process");

    check(run(PROGRAM "group", 1) == 5, "exit_group with other threads");
    check(run(PROGRAM "exit", 1) == 7, "slot after exit_group");

    // kill around the time of the exit_group: whoever comes first gives the status
    for (int i = 0; i < 12; i++)
    {
        pid = create_process(PROGRAM "group");
        delay(i * SETTLE / 20);
        int result = kill(pid, SIGKILL);
        status = -1;
        int joined = join_process(pid, &status);
        check(joined == 1 && ((result == 0 && (status == KILLED || status == 5)) || (result == -1 && status == 5)), "kill against exit_group");
    }

    char buffer[8] = {0};
    check(seek(fd, 0, SEEK_SET) == 0 && read(fd, buffer, 6) == 6 && buffer[0] == 'p' && buffer[5] == 't', "the parent's file");
    check(close(fd) == 0, "close the file");

    for (int i = 0; i < ROUNDS; i++)
    {
        pid = create_process(PROGRAM "join");
        status = -1;
        if (pid != 1 || kill(pid, SIGKILL) != 0 || join_process(pid, &status) != 1 || status != KILLED)
        {
            check(0, "create, kill, join loop");
            break;
        }
    }

    for (int i = 0; i < TABLE_ROUNDS; i++)
    {
        if (run(PROGRAM "tables", 1) != 7)
        {
            check(0, "children with many page tables");
            break;
        }
    }

    if (failures != 0) return 1;
    putstr("[Main] SUCCESS: kill ended every child.\n");
    return 0;
}
