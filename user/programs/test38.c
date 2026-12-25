// fork and getpid: private copies of memory, shared open files, pipes and shared memory, and the limits.
#include "stdio.h"
#include "stdlib.h"
#include "sync.h"
#include "syscall.h"

#define FILE_NAME "test38.txt"
#define PAGE 4096
#define PAGES 16
#define FORKS 200
#define SLOTS 8
#define KILLED 137

static int failures = 0;
static int global = 1;
static int readOnly[PAGE]; // several pages that are written before the fork only
static int stop = 0;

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

// only the child returns from a fork with 0, and it ends here
static void finish(void)
{
    exit(failures);
}

static void notify(int fd)
{
    char c = 's';
    write(fd, &c, 1);
}

static void await(int fd)
{
    char c = 0;
    check(read(fd, &c, 1) == 1 && c == 's', "a signal through a pipe");
}

static void basics(void)
{
    int parent = getpid();
    int pid = fork();
    if (pid == 0)
    {
        check(getpid() != parent, "getpid in the child");
        exit(100 + getpid());
    }
    check(pid > 0 && pid != parent && getpid() == parent, "fork returns the pid");
    check(join(pid) == 100 + pid, "the child's pid and exit code");
}

// both write the same variables, and each looks after the other has written
static void isolation(void)
{
    int down[2], up[2];
    check(pipe(down) == 0 && pipe(up) == 0, "pipes");
    int* heap = malloc(PAGES * PAGE);
    volatile int local = 2;
    for (int i = 0; i < PAGES * PAGE / 4; i++) heap[i] = i;
    for (int i = 0; i < PAGE; i++) readOnly[i] = i * 5;
    global = 1;

    int pid = fork();
    if (pid == 0)
    {
        check(global == 1 && local == 2 && heap[PAGE] == PAGE, "the child starts with the parent's memory");
        await(down[0]);
        check(global == 1 && local == 2 && heap[0] == 0, "the parent's writes stay with the parent");
        global = 30;
        local = 31;
        for (int i = 0; i < PAGES; i++) heap[i * PAGE / 4] = -i;
        notify(up[1]);
        await(down[0]);
        check(global == 30 && local == 31 && heap[PAGE / 4] == -1 && heap[PAGE / 4 + 1] == PAGE / 4 + 1, "the child's memory");
        for (int i = 0; i < PAGE; i++) check(readOnly[i] == i * 5, "a page that is only read");
        finish();
    }
    global = 20;
    local = 21;
    heap[0] = 22;
    notify(down[1]);
    await(up[0]);
    check(global == 20 && local == 21 && heap[0] == 22 && heap[PAGE / 4] == PAGE / 4, "the child's writes stay with the child");
    notify(down[1]);
    check(join(pid) == 0, "isolation: the child");
    for (int i = 0; i < PAGE; i++) check(readOnly[i] == i * 5, "a page that is only read, in the parent");
    free(heap);
    close(down[0]);
    close(down[1]);
    close(up[0]);
    close(up[1]);
}

// read() writes into a page that is shared: it needs a copy just like a store
static void kernelWrites(void)
{
    static char buffer[2 * PAGE];
    int down[2], up[2];
    check(pipe(down) == 0 && pipe(up) == 0, "pipes");
    buffer[PAGE] = 'a';
    int pid = fork();
    if (pid == 0)
    {
        check(read(down[0], buffer + PAGE, 1) == 1 && buffer[PAGE] == 'c', "read into a shared page, in the child");
        notify(up[1]);
        finish();
    }
    write(down[1], "c", 1);
    await(up[0]);
    check(buffer[PAGE] == 'a', "the parent's page after the child's read");
    check(join(pid) == 0, "kernel writes: the child");

    // the other way round: the parent reads while the child still has the page
    pid = fork();
    if (pid == 0)
    {
        await(down[0]);
        check(buffer[PAGE] == 'a', "the child's page after the parent's read");
        finish();
    }
    write(up[1], "p", 1);
    check(read(up[0], buffer + PAGE, 1) == 1 && buffer[PAGE] == 'p', "read into a shared page, in the parent");
    notify(down[1]);
    check(join(pid) == 0, "kernel writes: the second child");
    close(down[0]);
    close(down[1]);
    close(up[0]);
    close(up[1]);
}

static void files(void)
{
    char text[9] = "abcdefgh";
    create(FILE_NAME, 8);
    int fd = open(FILE_NAME);
    check(fd >= 0 && write(fd, text, 8) == 8 && seek(fd, 0, SEEK_SET) == 0, "write the file");
    int pid = fork();
    if (pid == 0)
    {
        check(read(fd, text, 3) == 3 && text[0] == 'a' && text[2] == 'c', "the child reads");
        close(fd);
        finish();
    }
    check(join(pid) == 0, "files: the child");
    check(tell(fd) == 3 && read(fd, text, 1) == 1 && text[0] == 'd', "the position is shared, the close is not");
    close(fd);

    int fds[2];
    check(pipe(fds) == 0, "a pipe");
    pid = fork();
    if (pid == 0)
    {
        close(fds[0]);
        for (int i = 0; i < 1000; i++) check(write(fds[1], &i, sizeof(i)) == sizeof(i), "write to the parent");
        finish();
    }
    close(fds[1]);
    int value = 0, count = 0;
    while (read(fds[0], &value, sizeof(value)) == sizeof(value))
    {
        check(value == count, "the data through the pipe");
        count++;
    }
    check(count == 1000 && join(pid) == 0, "the end of the pipe after the child");
    close(fds[0]);
}

static void sharedMemory(void)
{
    int* words = shm_map("test38", 2 * PAGE);
    check(words != NULL, "map");
    words[0] = 1;
    int pid = fork();
    if (pid == 0)
    {
        check(words[0] == 1, "the child has the mapping");
        words[0] = 2;
        words[PAGE / 4] = 3;
        // the same object, not a new one
        check(shm_map("test38", 2 * PAGE) == words && shm_unmap(words) == 0, "unmap in the child");
        finish();
    }
    check(join(pid) == 0, "shared memory: the child");
    check(words[0] == 2 && words[PAGE / 4] == 3, "shared memory stays shared");
    check(shm_unmap(words) == 0, "unmap in the parent");
    words = shm_map("test38", PAGE);
    check(words != NULL && words[0] == 0, "the object went with its last user");
    shm_unmap(words);
}

static void generations(void)
{
    int fds[2], go[2];
    check(pipe(fds) == 0 && pipe(go) == 0, "pipes");
    global = 1;
    int pid = fork();
    if (pid == 0)
    {
        global = 2;
        int grandchild = fork();
        if (grandchild == 0)
        {
            check(global == 2, "the grandchild has the child's memory");
            global = 3;
            char ok = failures == 0 ? 's' : 'f';
            write(fds[1], &ok, 1);
            finish();
        }
        check(grandchild > 0 && join(grandchild) == 0 && global == 2, "a grandchild");

        // this one outlives its parent
        if (fork() == 0)
        {
            await(go[0]);
            char ok = global == 2 ? 's' : 'f';
            write(fds[1], &ok, 1);
            finish();
        }
        finish();
    }
    close(fds[1]);
    await(fds[0]);
    check(join(pid) == 0 && global == 1, "generations: the child");
    notify(go[1]);
    await(fds[0]);
    char c;
    check(read(fds[0], &c, 1) == 0, "the end of the pipe after every generation");
    close(fds[0]);
    close(go[0]);
    close(go[1]);
}

static void many(void)
{
    for (int i = 0; i < FORKS; i++)
    {
        global = i;
        int pid = fork();
        if (pid == 0) exit(global & 63);
        if (pid <= 0 || join(pid) != (i & 63))
        {
            check(0, "many forks in a row");
            return;
        }
    }
}

static void spinner(void* arg)
{
    (void)arg;
    // writes all the time, also while the main thread forks
    while (!__atomic_load_n(&stop, __ATOMIC_SEQ_CST)) global++;
}

static void forker(void* arg)
{
    *(int*)arg = fork();
    if (*(int*)arg == 0) exit(1);
}

static void threads(void)
{
    int result = 0;
    int tid = thread_create(forker, &result);
    check(thread_join(tid) == 0 && result == -1, "fork from a second thread");

    stop = 0;
    tid = thread_create(spinner, 0);
    for (int i = 0; i < 10; i++)
    {
        int pid = fork();
        if (pid == 0)
        {
            // only the main thread is there
            check(thread_join(tid) == -1, "no other thread in the child");
            int value = global;
            for (volatile int j = 0; j < 20000; j++);
            check(global == value, "nobody else writes the child's memory");
            finish();
        }
        check(join(pid) == 0, "fork while a thread writes");
    }
    __atomic_store_n(&stop, 1, __ATOMIC_SEQ_CST);
    thread_join(tid);
}

static void inherited(void)
{
    static mtx_t mutex;
    int* top = sbrk(PAGE);
    *top = 7;
    nice(3);
    mtx_lock(&mutex);
    int pid = fork();
    if (pid == 0)
    {
        check(nice(0) == 3, "the nice value");
        check(mtx_unlock(&mutex) == 0, "a mutex of the main thread");
        check(*top == 7 && sbrk(0) == (char*)top + PAGE, "the program break");
        check((int)sbrk(-PAGE) != -1, "shrink in the child");
        finish();
    }
    check(join(pid) == 0 && *top == 7, "inherited: the child");
    check(mtx_unlock(&mutex) == 0, "the parent's mutex");
    nice(-3);
    sbrk(-PAGE);
}

static void kills(void)
{
    // killed before or after it first runs
    for (int i = 0; i < 20; i++)
    {
        int pid = fork();
        if (pid == 0)
            while (1) yield();
        check(pid > 0 && kill(pid, SIGKILL) == 0 && join(pid) == KILLED, "kill a new child");
    }

    // the parent is killed while it forks
    for (int i = 0; i < 20; i++)
    {
        int fds[2];
        check(pipe(fds) == 0, "a pipe");
        int pid = fork();
        if (pid == 0)
        {
            close(fds[0]);
            notify(fds[1]);
            while (1)
            {
                int child = fork();
                if (child == 0) exit(0);
                if (child > 0) join(child);
            }
        }
        close(fds[1]);
        await(fds[0]);
        if (i % 2) yield();
        check(kill(pid, SIGKILL) == 0 && join(pid) == KILLED, "kill a forking parent");
        // its children hold the write end: the end of the pipe says that they are gone
        char c;
        check(read(fds[0], &c, 1) == 0, "the children of the killed parent");
        close(fds[0]);
    }
}

static void slots(void)
{
    for (int round = 0; round < 2; round++)
    {
        int fds[2];
        int pids[SLOTS];
        int count = 0;
        check(pipe(fds) == 0, "a pipe");
        while (count < SLOTS)
        {
            int pid = fork();
            if (pid == 0)
            {
                close(fds[1]);
                char c;
                exit(read(fds[0], &c, 1));
            }
            if (pid < 0) break;
            check(pid != 0, "never pid 0");
            pids[count++] = pid;
        }
        check(count == SLOTS - 1, "fork until there is no slot");
        check(fork() == -1, "no slot: -1 again");
        close(fds[0]);
        close(fds[1]);
        for (int i = 0; i < count; i++) check(join(pids[i]) == 0, "the children end");
    }
}

int main()
{
    basics();
    isolation();
    kernelWrites();
    files();
    sharedMemory();
    generations();
    many();
    threads();
    inherited();
    kills();
    slots();

    if (failures != 0) return 1;
    putstr("[Main] SUCCESS: fork.\n");
    return 0;
}
