// pipes: a pipeline through a child, end of input, closed ends. A write of up to 4 KB is never interleaved with another.
#include "stdio.h"
#include "syscall.h"

#define PROGRAM "programs/test35.elf "
#define FILE_NAME "test35.txt"
#define FILE_SIZE 6000
#define TOTAL (64 * 1024)
#define CHUNK 3000
#define WRITERS 3
#define RECORDS 20
#define RECORD 1000
#define MAX_PIPES 32
#define KILLED 137
// long enough to reach a blocking call
#define SETTLE 100000

static int failures = 0;
static int shared[2];

static void check(int ok, const char* what)
{
    if (ok) return;
    write(2, "[Main] FAILURE: ", 16);
    int length = 0;
    while (what[length]) length++;
    write(2, (void*)what, length);
    write(2, "\n", 1);
    failures++;
}

static void delay(int loops)
{
    for (volatile int i = 0; i < loops; i++);
}

static unsigned char pattern(int i)
{
    return (unsigned char)(i * 7 + i / 251);
}

// reads until size bytes are there or the input ends
static int readAll(int fd, char* out, int size)
{
    int total = 0;
    while (total < size)
    {
        int n = read(fd, out + total, size - total);
        if (n <= 0) break;
        total += n;
    }
    return total;
}

static void producer(void* arg)
{
    int fd = (int)arg;
    static char data[CHUNK];
    for (int sent = 0; sent < TOTAL;)
    {
        int n = TOTAL - sent < CHUNK ? TOTAL - sent : CHUNK;
        for (int i = 0; i < n; i++) data[i] = pattern(sent + i);
        if (write(fd, data, n) != n)
        {
            check(0, "write into the pipeline");
            break;
        }
        sent += n;
    }
    close(fd);
}

static void recordWriter(void* arg)
{
    char record[RECORD];
    for (int i = 0; i < RECORD; i++) record[i] = 'a' + (int)arg;
    for (int i = 0; i < RECORDS; i++) check(write(shared[1], record, RECORD) == RECORD, "write a record");
}

static void blockedReader(void* arg)
{
    (void)arg;
    char c;
    check(read(shared[0], &c, 1) == 0, "closing the write end wakes a reader with 0");
}

static void blockedWriter(void* arg)
{
    (void)arg;
    char data = 0;
    check(write(shared[1], &data, 1) == -1, "closing the read end wakes a writer with -1");
}

// what a child does is chosen by its argument
static int child(const char* mode)
{
    static char data[CHUNK];
    if (mode[0] == 'c') // copy: stdin to stdout, one added to every byte
    {
        int n;
        while ((n = read(STDIN, data, sizeof(data))) > 0)
        {
            for (int i = 0; i < n; i++) data[i]++;
            if (write(1, data, n) != n) return 1;
        }
        return n;
    }
    if (mode[0] == 'f') // file: stdin is a file
    {
        if (readAll(STDIN, data, CHUNK) != CHUNK) return 1;
        for (int i = 0; i < CHUNK; i++)
            if ((unsigned char)data[i] != pattern(i)) return 2;
        return 7;
    }
    // block: a pipe nobody writes
    int fds[2];
    if (pipe(fds) != 0) return 1;
    read(fds[0], data, 1);
    return 2;
}

static void pipeline(void)
{
    int down[2], up[2];
    check(pipe(down) == 0 && pipe(up) == 0, "create the pipeline");
    int pid = create_process_io(PROGRAM "copy", down[0], up[1]);
    check(pid > 0, "start the child");
    close(down[0]);
    close(up[1]);
    int tid = thread_create(producer, (void*)down[1]);

    static char data[5000];
    int received = 0;
    unsigned int sum = 0, expected = 0;
    int n;
    while ((n = read(up[0], data, sizeof(data))) > 0)
        for (int i = 0; i < n; i++) sum = sum * 31 + (unsigned char)data[i], received++;
    for (int i = 0; i < TOTAL; i++) expected = expected * 31 + (unsigned char)(pattern(i) + 1);
    check(n == 0 && received == TOTAL && sum == expected, "data through the child and back");

    int status = -1;
    thread_join(tid);
    check(join_process(pid, &status) == 1 && status == 0, "the child saw the end");
    check(close(up[0]) == 0, "close the pipeline");
}

static void ends(void)
{
    int fds[2];
    char data[8];
    check(pipe(fds) == 0, "create");
    check(write(fds[0], "x", 1) == -1 && read(fds[1], data, 1) == -1 && seek(fds[0], 0, SEEK_SET) == -1, "wrong end");
    check(write(fds[1], "abc", 3) == 3 && close(fds[1]) == 0, "write and close");
    check(read(fds[0], data, 8) == 3 && data[0] == 'a' && data[2] == 'c', "short read");
    check(read(fds[0], data, 8) == 0 && read(fds[0], data, 8) == 0, "end of input");
    close(fds[0]);

    check(pipe(fds) == 0 && close(fds[0]) == 0 && write(fds[1], "x", 1) == -1, "write without a reader");
    close(fds[1]);

    check(pipe(shared) == 0, "create");
    int tid = thread_create(blockedReader, 0);
    delay(SETTLE);
    close(shared[1]);
    thread_join(tid);
    close(shared[0]);

    static char full[4096];
    check(pipe(shared) == 0 && write(shared[1], full, sizeof(full)) == sizeof(full), "fill the pipe");
    tid = thread_create(blockedWriter, 0);
    delay(SETTLE);
    close(shared[0]);
    thread_join(tid);
    close(shared[1]);
}

static void records(void)
{
    check(pipe(shared) == 0, "create");
    int tids[WRITERS];
    for (int i = 0; i < WRITERS; i++) tids[i] = thread_create(recordWriter, (void*)i);
    int counts[WRITERS] = {0};
    char record[RECORD];
    for (int i = 0; i < WRITERS * RECORDS; i++)
    {
        check(readAll(shared[0], record, RECORD) == RECORD, "read a record");
        int whole = 1;
        for (int j = 1; j < RECORD; j++) whole &= record[j] == record[0];
        check(whole, "records are not interleaved");
        if (record[0] >= 'a' && record[0] < 'a' + WRITERS) counts[record[0] - 'a']++;
    }
    for (int i = 0; i < WRITERS; i++)
    {
        thread_join(tids[i]);
        check(counts[i] == RECORDS, "every record arrived");
    }
    close(shared[0]);
    close(shared[1]);
}

static void fileInput(void)
{
    static char data[FILE_SIZE];
    for (int i = 0; i < FILE_SIZE; i++) data[i] = pattern(i);
    create(FILE_NAME, FILE_SIZE);
    int fd = open(FILE_NAME);
    check(fd >= 0 && write(fd, data, FILE_SIZE) == FILE_SIZE && seek(fd, 0, SEEK_SET) == 0, "write the file");
    int pid = create_process_io(PROGRAM "file", fd, -1);
    close(fd);
    int status = -1;
    check(pid > 0 && join_process(pid, &status) == 1 && status == 7, "a file as stdin");
    check(create_process_io(PROGRAM "file", 99, -1) == -1 && create_process_io(PROGRAM "file", -1, 99) == -1, "bad fd");
}

static void killBlocked(void)
{
    int pid = create_process(PROGRAM "block");
    delay(SETTLE);
    int status = -1;
    check(pid > 0 && kill(pid, SIGKILL) == 0 && join_process(pid, &status) == 1 && status == KILLED, "kill a blocked reader");
}

static void limit(void)
{
    int fds[MAX_PIPES][2];
    int extra[2];
    for (int round = 0; round < 2; round++)
    {
        for (int i = 0; i < MAX_PIPES; i++) check(pipe(fds[i]) == 0, "32 pipes");
        check(pipe(extra) == -1, "no 33rd pipe");
        check(close(fds[5][0]) == 0 && pipe(extra) == -1, "a pipe with one end open still counts");
        check(close(fds[5][1]) == 0 && pipe(fds[5]) == 0, "reuse after closing");
        for (int i = 0; i < MAX_PIPES; i++) close(fds[i][0]), close(fds[i][1]);
    }
}

int main(int argc, char** argv)
{
    if (argc > 1) return child(argv[1]);

    pipeline();
    ends();
    records();
    fileInput();
    killBlocked();
    // also shows that nothing above, the killed child included, left a pipe behind
    limit();

    if (failures != 0) return 1;
    putstr("[Main] SUCCESS: pipes.\n");
    return 0;
}
