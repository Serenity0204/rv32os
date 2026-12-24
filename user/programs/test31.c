// Four threads and two child processes read and write one file at once, through their own and a shared fd,
// in neighbouring byte ranges of the same blocks, while one thread closes an fd another one is reading.
#include "stdio.h"
#include "syscall.h"

#define PROGRAM "programs/test31.elf "
#define FILE_NAME "test31.txt"
#define FILE_SIZE (3 * 4096)
#define HEADER 512
#define WRITERS 6 // 0..3 threads, 4 and 5 child processes
#define RECORD 16
#define RECORDS ((FILE_SIZE - HEADER) / (WRITERS * RECORD))
#define ROUNDS 3
#define CLOSES 40

static int sharedFd;
static int ownFd[2]; // writers 2 and 3
static int victimFd;
static mutex_t sharedLock;
static int failures = 0;

static void check(int ok, const char* what)
{
    if (ok) return;
    putstr("[Main] FAILURE: ");
    putstr(what);
    putstr("\n");
    __atomic_add_fetch(&failures, 1, __ATOMIC_SEQ_CST);
}

static char value(int writer, int record, int round)
{
    return (char)(writer * 37 + record * 5 + round * 11 + 1);
}

// seek and transfer of a shared fd belong together
static int recordIo(int fd, int writer, int record, char* data, int writing)
{
    if (fd == sharedFd) mutex_lock(&sharedLock);
    int offset = HEADER + (record * WRITERS + writer) * RECORD;
    int done = -1;
    if (seek(fd, offset, SEEK_SET) == offset) done = writing ? write(fd, data, RECORD) : read(fd, data, RECORD);
    if (fd == sharedFd) mutex_unlock(&sharedLock);
    return done;
}

static void writeSlice(int fd, int writer)
{
    char data[RECORD];
    for (int round = 0; round < ROUNDS; round++)
    {
        for (int record = 0; record < RECORDS; record++)
        {
            for (int i = 0; i < RECORD; i++) data[i] = value(writer, record, round);
            check(recordIo(fd, writer, record, data, 1) == RECORD, "write");
        }
        for (int record = 0; record < RECORDS; record++)
        {
            check(recordIo(fd, writer, record, data, 0) == RECORD, "read back");
            for (int i = 0; i < RECORD; i++) check(data[i] == value(writer, record, round), "lost or foreign bytes");
        }
    }
}

static void writer(void* arg)
{
    int id = (int)arg;
    writeSlice(id < 2 ? sharedFd : ownFd[id - 2], id);
}

// reads the header through victimFd while main closes it: all of it or an error
static void reader(void* arg)
{
    (void)arg;
    static char data[2 * HEADER];
    for (int i = 0; i < 4 * CLOSES; i++)
    {
        int fd = __atomic_load_n(&victimFd, __ATOMIC_SEQ_CST);
        seek(fd, 0, SEEK_SET);
        int got = read(fd, data, HEADER);
        check(got >= -1 && got <= HEADER, "read of a closed fd");
        // main may seek in between, but only to the start, so what was read is header
        for (int k = 0; k < got && k < HEADER / 2; k++) check(data[k] == 'H', "header");
    }
}

int main(int argc, char** argv)
{
    if (argc > 1)
    {
        int fd = open(FILE_NAME);
        check(fd >= 0, "open");
        writeSlice(fd, argv[1][0] - '0');
        return failures;
    }

    create(FILE_NAME, FILE_SIZE);
    sharedFd = open(FILE_NAME);
    sharedLock = mutex_create();
    static char content[FILE_SIZE];
    for (int i = 0; i < HEADER; i++) content[i] = 'H';
    check(sharedFd >= 0 && write(sharedFd, content, HEADER) == HEADER, "header write");

    int children[2];
    children[0] = create_process(PROGRAM "4");
    children[1] = create_process(PROGRAM "5");

    // opened before victimFd: a closed victim's number only comes back as the next victim
    for (int i = 0; i < 2; i++)
    {
        ownFd[i] = open(FILE_NAME);
        check(ownFd[i] >= 0, "open");
    }

    int tids[4];
    for (int i = 0; i < 3; i++) tids[i] = thread_create(writer, (void*)i);
    victimFd = open(FILE_NAME);
    check(victimFd >= 0, "open the victim");
    tids[3] = thread_create(reader, 0);
    for (int i = 0; i < CLOSES; i++)
    {
        seek(victimFd, 0, SEEK_SET);
        check(close(victimFd) == 0, "close");
        int fd = open(FILE_NAME);
        check(fd >= 0, "reopen");
        __atomic_store_n(&victimFd, fd, __ATOMIC_SEQ_CST);
    }
    // the fourth writer
    writer((void*)3);
    for (int i = 0; i < 4; i++) check(tids[i] >= 0 && thread_join(tids[i]) == 0, "join thread");
    for (int i = 0; i < 2; i++)
    {
        int status = -1;
        check(children[i] >= 0 && join_process(children[i], &status) == 1 && status == 0, "child");
    }

    int fd = open(FILE_NAME);
    check(read(fd, content, FILE_SIZE) == FILE_SIZE, "final read");
    for (int i = 0; i < HEADER; i++) check(content[i] == 'H', "final header");
    for (int w = 0; w < WRITERS; w++)
    {
        for (int record = 0; record < RECORDS; record++)
        {
            char* data = content + HEADER + (record * WRITERS + w) * RECORD;
            for (int i = 0; i < RECORD; i++) check(data[i] == value(w, record, ROUNDS - 1), "final content");
        }
    }
    close(fd);
    close(ownFd[0]);
    close(ownFd[1]);
    close(sharedFd);

    if (failures == 0) putstr("[Main] SUCCESS: files shared by threads and processes.\n");
    return failures;
}
