// exec and dup2: what is kept and what is gone, redirection and pipelines with fork.
#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "syscall.h"

#define SELF "programs/test40.elf"
#define DATA_FILE "test40.txt"
#define OUT_FILE "test40.out"
#define BAD_FILE "test40.bad"
#define PAGE 4096
#define HEAP 0x01000000
#define EXECS 100
#define KILLED 137

static int failures = 0;
static int global = 1;
static int zeros[4 * PAGE];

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

// this program again, with other arguments: returns only on failure
static int again(const char* mode, int a, int b)
{
    char line[128];
    snprintf(line, sizeof(line), "%s %s %d %d", SELF, mode, a, b);
    return exec(line);
}

// the new program after fork: what a child does
static int run(const char* mode, int a, int b)
{
    int pid = fork();
    if (pid == 0)
    {
        again(mode, a, b);
        exit(100);
    }
    return join(pid);
}

// stdin to stdout in upper case
static int filter(int pid)
{
    check(getpid() == pid, "exec keeps the pid");
    char buffer[64];
    int n;
    while ((n = read(0, buffer, sizeof(buffer))) > 0)
    {
        for (int i = 0; i < n; i++)
            if (buffer[i] >= 'a' && buffer[i] <= 'z') buffer[i] -= 'a' - 'A';
        check(write(1, buffer, n) == n, "write of the filter");
    }
    return failures == 0 ? 7 : 1;
}

static void pipeline(void)
{
    int down[2], up[2];
    check(pipe(down) == 0 && pipe(up) == 0, "pipes");
    int pid = fork();
    if (pid == 0)
    {
        check(dup2(down[0], 0) == 0 && dup2(up[1], 1) == 1, "dup2 onto stdin and stdout");
        close(down[0]);
        close(down[1]);
        close(up[0]);
        close(up[1]);
        again("filter", getpid(), 0);
        exit(100);
    }
    close(down[0]);
    close(up[1]);
    check(write(down[1], "through two pipes", 17) == 17, "write to the filter");
    close(down[1]);
    char text[32];
    int n = 0, got;
    while ((got = read(up[0], text + n, sizeof(text) - 1 - n)) > 0) n += got;
    text[n] = 0;
    check(strcmp(text, "THROUGH TWO PIPES") == 0, "the answer of the filter");
    check(join(pid) == 7, "the exit code of the new program");
    close(up[0]);
}

static void redirect(void)
{
    create(OUT_FILE, 32);
    int pid = fork();
    if (pid == 0)
    {
        int fd = open(OUT_FILE);
        dup2(fd, 1);
        close(fd);
        again("print", 0, 0);
        exit(100);
    }
    check(join(pid) == 0, "redirect to a file: the child");
    char text[32] = {0};
    int fd = open(OUT_FILE);
    check(read(fd, text, sizeof(text) - 1) > 0 && strcmp(text, "from the new program") == 0, "stdout in a file");
    close(fd);
}

static void errors(void)
{
    char longLine[200];
    memset(longLine, 'x', sizeof(longLine) - 1);
    longLine[sizeof(longLine) - 1] = 0;
    check(exec("programs/missing.elf") == -1, "exec of a missing file");
    check(exec("") == -1 && exec("   ") == -1 && exec(longLine) == -1, "exec without a program name");

    create(BAD_FILE, 512);
    int fd = open(BAD_FILE);
    check(exec(BAD_FILE) == -1, "exec of a file that is no ELF");

    // a real header whose entry is in no executable segment
    static char header[512];
    int self = open(SELF);
    check(read(self, header, sizeof(header)) == sizeof(header), "read the header");
    memset(header + 24, 0, 4);
    check(write(fd, header, sizeof(header)) == sizeof(header), "write the header");
    check(exec(BAD_FILE) == -1, "exec with a bad entry");
    close(self);
    close(fd);
    check(global == 1 && zeros[0] == 0, "the caller goes on");

    int pid = fork();
    if (pid == 0)
    {
        exec((const char*)0);
        exit(100);
    }
    check(join(pid) == -1, "exec with a bad pointer");
}

// runs in the new program: the memory of the old one is gone
static int fresh(int fd, int pid)
{
    check(getpid() == pid, "the pid");
    check(global == 1, "globals start over");
    for (int i = 0; i < 4 * PAGE; i += PAGE) check(zeros[i] == 0, "bss starts over");
    check(sbrk(0) == (void*)HEAP, "the program break starts over");
    check(nice(0) == 4, "the nice value is kept");

    char c = 0;
    check(tell(fd) == 3 && read(fd, &c, 1) == 1 && c == 'd', "an open fd keeps its position");

    int* words = shm_map("test40", PAGE);
    check(words != NULL && words[0] == 0, "the object went with its last user");
    shm_unmap(words);
    return failures == 0 ? 9 : 1;
}

static void memory(void)
{
    create(DATA_FILE, 8);
    int fd = open(DATA_FILE);
    check(write(fd, "abcdefgh", 8) == 8 && seek(fd, 0, SEEK_SET) == 0, "write the file");

    int pid = fork();
    if (pid == 0)
    {
        char text[3];
        read(fd, text, 3);
        global = 5;
        for (int i = 0; i < 4 * PAGE; i++) zeros[i] = i + 1;
        int* heap = sbrk(4 * PAGE);
        heap[0] = 1;
        int* words = shm_map("test40", PAGE);
        check(words != NULL, "map");
        words[0] = 1;
        nice(4);
        if (failures == 0) again("fresh", fd, getpid());
        exit(100);
    }
    check(join(pid) == 9, "memory: the new program");
    close(fd);

    // still mapped here: the object stays
    int* words = shm_map("test40b", PAGE);
    words[0] = 6;
    pid = fork();
    if (pid == 0)
    {
        again("exit", 0, 0);
        exit(100);
    }
    check(join(pid) == 0 && words[0] == 6, "shared memory of others stays");
    int shm = (int)words;
    pid = fork();
    if (pid == 0)
    {
        again("touch", shm, 0);
        exit(100);
    }
    check(join(pid) == -1, "the new program has no mapping");
    shm_unmap(words);

    pid = fork();
    if (pid == 0)
    {
        int* heap = sbrk(PAGE);
        *heap = 1;
        again("touch", (int)heap, 0);
        exit(100);
    }
    check(join(pid) == -1, "the old heap is not mapped");
}

static void idle(void* arg)
{
    char c;
    read((int)arg, &c, 1);
}

static void execInThread(void* arg)
{
    *(int*)arg = again("exit", 3, 0);
}

static void threads(void)
{
    int pid = fork();
    if (pid == 0)
    {
        int fds[2];
        pipe(fds);
        int tid = thread_create(idle, (void*)fds[0]);
        check(again("exit", 0, 0) == -1, "exec with a second thread");
        write(fds[1], "x", 1);
        check(thread_join(tid) == 0, "join");

        int result = 0;
        tid = thread_create(execInThread, &result);
        check(thread_join(tid) == 0 && result == -1, "exec from a second thread");

        // finished and never joined: their slots are free in the new program
        for (int i = 0; i < 4; i++) thread_create(execInThread, &result);
        // no join: wait until they are gone
        if (failures == 0)
            while (again("threads", 0, 0) == -1) yield();
        exit(100);
    }
    check(join(pid) == 11, "exec after the threads ended");
}

static void count(void* arg)
{
    __atomic_add_fetch((int*)arg, 1, __ATOMIC_SEQ_CST);
}

static int newThreads(void)
{
    int tids[4];
    int done = 0;
    check(thread_join(1) == -1, "no thread of the old program");
    for (int i = 0; i < 4; i++)
    {
        tids[i] = thread_create(count, &done);
        check(tids[i] == i + 1, "every slot is free");
    }
    for (int i = 0; i < 4; i++) thread_join(tids[i]);
    check(done == 4, "the new threads ran");
    return failures == 0 ? 11 : 1;
}

// each round takes memory that would run out if one exec kept it
static int rounds(int n)
{
    char* heap = sbrk(64 * PAGE);
    for (int i = 0; i < 64; i++) heap[i * PAGE] = (char)n;
    check(global == 1, "globals in a row");
    global = 2;
    if (n == EXECS || failures != 0) return failures == 0 ? 13 : 1;
    again("loop", n + 1, 0);
    return 1;
}

static void killed(void)
{
    for (int i = 0; i < 30; i++)
    {
        int fds[2];
        check(pipe(fds) == 0, "a pipe");
        int pid = fork();
        if (pid == 0)
        {
            close(fds[0]);
            again("forever", 0, 0);
            exit(100);
        }
        close(fds[1]);
        for (int j = 0; j < i; j++) yield();
        check(kill(pid, SIGKILL) == 0 && join(pid) == KILLED, "kill during exec");
        char c;
        check(read(fds[0], &c, 1) == 0, "the fds of the killed process");
        close(fds[0]);
    }
}

static void arguments(void)
{
    int pid = fork();
    if (pid == 0)
    {
        exec("  " SELF "  args one  two three ");
        exit(100);
    }
    check(join(pid) == 15, "arguments");
}

static void duplicator(void* arg)
{
    for (int i = 0; i < 200; i++)
    {
        check(dup2((int)arg, 20) == 20, "dup2 in two threads");
        // the other thread may have closed it
        close(20);
    }
}

static void duplicates(void)
{
    check(dup2(-1, 5) == -1 && dup2(100, 5) == -1 && dup2(1024, 5) == -1, "dup2 of a fd that is not open");
    check(dup2(1, -1) == -1 && dup2(1, 1024) == -1, "dup2 out of range");
    check(dup2(1, 1) == 1 && dup2(100, 100) == -1, "dup2 onto itself");

    int fd = open(DATA_FILE);
    char c = 0;
    check(dup2(fd, fd) == fd && dup2(fd, 1023) == 1023 && dup2(fd, 10) == 10, "dup2 of a file");
    check(read(fd, &c, 1) == 1 && c == 'a' && read(10, &c, 1) == 1 && c == 'b' && tell(1023) == 2, "one position");
    check(dup2(100, 10) == -1 && tell(10) == 2, "a failed dup2 keeps newFd");
    close(fd);
    close(1023);
    check(read(10, &c, 1) == 1 && c == 'c', "closing one keeps the other");

    // what was open on newFd is closed: here the only write end of a pipe
    int fds[2];
    check(pipe(fds) == 0 && dup2(10, fds[1]) == fds[1], "dup2 onto a pipe end");
    check(read(fds[0], &c, 1) == 0, "the old handle of newFd is closed");
    close(fds[0]);
    close(fds[1]);
    close(10);

    check(pipe(fds) == 0, "a pipe");
    int tid = thread_create(duplicator, (void*)fds[1]);
    duplicator((void*)fds[1]);
    thread_join(tid);
    close(fds[1]);
    check(read(fds[0], &c, 1) == 0, "no reference is left behind");
    close(fds[0]);
}

int main(int argc, char** argv)
{
    if (argc == 1)
    {
        errors();
        pipeline();
        redirect();
        memory();
        threads();
        check(run("loop", 1, 0) == 13, "many execs in a row");
        killed();
        arguments();
        duplicates();
        if (failures != 0) return 1;
        // the first process too
        again("final", getpid(), 0);
        return 1;
    }

    const char* mode = argv[1];
    if (strcmp(mode, "args") == 0)
    {
        int ok = argc == 5 && argv[5] == 0 && strcmp(argv[0], SELF) == 0 && strcmp(argv[2], "one") == 0 &&
                 strcmp(argv[3], "two") == 0 && strcmp(argv[4], "three") == 0;
        return ok ? 15 : 1;
    }

    int a = atoi(argv[2]);
    if (strcmp(mode, "filter") == 0) return filter(a);
    if (strcmp(mode, "print") == 0)
    {
        putstr("from the new program");
        return 0;
    }
    if (strcmp(mode, "exit") == 0) return a;
    if (strcmp(mode, "touch") == 0) return *(volatile int*)a;
    if (strcmp(mode, "fresh") == 0) return fresh(a, atoi(argv[3]));
    if (strcmp(mode, "threads") == 0) return newThreads();
    if (strcmp(mode, "loop") == 0) return rounds(a);
    if (strcmp(mode, "forever") == 0)
    {
        again("forever", 0, 0);
        return 1;
    }
    check(strcmp(mode, "final") == 0 && getpid() == a, "exec of the first process");
    if (failures != 0) return 1;
    putstr("[Main] SUCCESS: exec and dup2.\n");
    return 0;
}
