// mmap and munmap: anonymous and file mappings, partial unmapping, protection, code in mappings, fork, exec, swap and limits.
// ram: 8
#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "sync.h"
#include "syscall.h"
#include "sysdef.h"

#define SELF "programs/test42.elf"
#define FILE_NAME "test42.txt"
#define BIG_FILE "test42b.txt"
#define PAGE 4096
#define MB (1024 * 1024)
#define REGION (32 * MB)
#define AREAS 64
#define FILE_SIZE (5 * PAGE + 100)
#define BIG_PAGES 64
#define HOG (6 * MB) // more than the frame pool
#define ROUNDS 1000
#define SHARED_PAGES 600 // more than half of the frame pool
#define CRASHED (-1)

#define RW (PROT_READ | PROT_WRITE)
#define RWX (RW | PROT_EXEC)

static int failures = 0;

static void check(int ok, const char* what)
{
    if (ok) return;
    putstr("[Main] FAILURE: ");
    putstr(what);
    putstr("\n");
    failures++;
}

// the exit code of a child, -2 when there is none
static int join(int pid)
{
    int status = -2;
    if (pid <= 0 || join_process(pid, &status) != 1) return -2;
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

static void* anonymous(unsigned int length, int prot)
{
    return mmap(NULL, length, prot, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
}

static unsigned char pattern(int i)
{
    return (unsigned char)(i * 7 + i / PAGE + 1);
}

static int isZero(const char* p, int length)
{
    for (int i = 0; i < length; i++)
        if (p[i] != 0) return 0;
    return 1;
}

// the bytes of the file at offset, zeros past its end
static int isFile(const unsigned char* p, int offset, int length, int size)
{
    for (int i = 0; i < length; i++)
        if (p[i] != (offset + i < size ? pattern(offset + i) : 0)) return 0;
    return 1;
}

static void makeFile(const char* name, int size)
{
    unsigned char buffer[512];
    create(name, size);
    int fd = open(name);
    for (int done = 0; done < size; done += sizeof(buffer))
    {
        for (int i = 0; i < (int)sizeof(buffer); i++) buffer[i] = pattern(done + i);
        int count = size - done < (int)sizeof(buffer) ? size - done : (int)sizeof(buffer);
        check(write(fd, buffer, count) == count, "writing the test file");
    }
    close(fd);
}

static void anonymousMemory(void)
{
    char* p = anonymous(8 * PAGE, RW);
    check(p != MAP_FAILED && ((unsigned int)p % PAGE) == 0, "a mapping");
    check(isZero(p, 8 * PAGE), "anonymous memory is zero");
    for (int i = 0; i < 8 * PAGE; i++) p[i] = (char)pattern(i);
    yield();
    int same = 1;
    for (int i = 0; i < 8 * PAGE; i++) same &= (unsigned char)p[i] == pattern(i);
    check(same, "anonymous memory keeps data");

    // a length in the middle of a page is rounded up
    char* q = anonymous(1, RW);
    q[PAGE - 1] = 1;
    check(q != MAP_FAILED && (q + PAGE <= p || q >= p + 8 * PAGE), "no overlap");
    char* r = anonymous(3 * PAGE, RW);
    check(r != MAP_FAILED && (r + 3 * PAGE <= q || r >= q + PAGE) && (r + 3 * PAGE <= p || r >= p + 8 * PAGE), "no overlap of three");
    r[0] = 3;
    check(munmap(p, 8 * PAGE) == 0, "munmap");
    char* again = anonymous(8 * PAGE, RW);
    check(again == p && isZero(again, 8 * PAGE), "a freed range is used again, zeroed");
    // too long for the hole, then one that fits
    check(munmap(again, 8 * PAGE) == 0, "munmap again");
    char* longer = anonymous(9 * PAGE, RW);
    char* shorter = anonymous(2 * PAGE, RW);
    check(longer != p && shorter == p, "the lowest range that fits");
    check(munmap(longer, 9 * PAGE) == 0 && munmap(shorter, 2 * PAGE) == 0 && munmap(q, 1) == 0 && munmap(r, 3 * PAGE) == 0, "all unmapped");
}

static void badArguments(void)
{
    int anon = MAP_PRIVATE | MAP_ANONYMOUS;
    check(mmap(NULL, 0, RW, anon, -1, 0) == MAP_FAILED, "length 0");
    check(mmap(NULL, REGION + 1, RW, anon, -1, 0) == MAP_FAILED, "length over the region");
    check(mmap(NULL, 0xFFFFFFFFu, RW, anon, -1, 0) == MAP_FAILED, "length -1");
    check(mmap(NULL, PAGE, RW, MAP_ANONYMOUS, -1, 0) == MAP_FAILED, "no MAP_PRIVATE");
    check(mmap(NULL, PAGE, RW, anon | MAP_SHARED, -1, 0) == MAP_FAILED, "MAP_SHARED");
    check(mmap(NULL, PAGE, RW, MAP_SHARED | MAP_ANONYMOUS, -1, 0) == MAP_FAILED, "MAP_SHARED alone");
    check(mmap(NULL, PAGE, RW, anon | MAP_FIXED, -1, 0) == MAP_FAILED, "MAP_FIXED");
    check(mmap(NULL, PAGE, RW, anon | 0x40, -1, 0) == MAP_FAILED, "an unknown flag");
    check(mmap(NULL, PAGE, 8, anon, -1, 0) == MAP_FAILED, "an unknown protection bit");

    int fd = open(FILE_NAME);
    int fds[2];
    check(pipe(fds) == 0, "pipe");
    check(mmap(NULL, PAGE, PROT_READ, MAP_PRIVATE, -1, 0) == MAP_FAILED, "fd -1");
    check(mmap(NULL, PAGE, PROT_READ, MAP_PRIVATE, 900, 0) == MAP_FAILED, "a closed fd");
    check(mmap(NULL, PAGE, PROT_READ, MAP_PRIVATE, 100000, 0) == MAP_FAILED, "an fd out of range");
    check(mmap(NULL, PAGE, PROT_READ, MAP_PRIVATE, 1, 0) == MAP_FAILED, "the console");
    check(mmap(NULL, PAGE, PROT_READ, MAP_PRIVATE, fds[0], 0) == MAP_FAILED, "a pipe");
    check(mmap(NULL, PAGE, PROT_READ, MAP_PRIVATE, fd, -PAGE) == MAP_FAILED, "a negative offset");
    check(mmap(NULL, PAGE, PROT_READ, MAP_PRIVATE, fd, 100) == MAP_FAILED, "an offset not page aligned");
    close(fds[0]);
    close(fds[1]);
    close(fd);

    char* p = anonymous(PAGE, RW);
    check(munmap(p + 1, PAGE) == -1, "an address not page aligned");
    check(munmap(p, 0) == -1, "munmap of length 0");
    check(munmap(NULL, PAGE) == -1, "munmap below the region");
    check(munmap((void*)0x04000000, PAGE) == -1, "munmap of shared memory");
    check(munmap(p + REGION, PAGE) == -1, "munmap above the region");
    check(munmap(p, REGION + PAGE) == -1, "munmap past the end of the region");
    check(munmap(p, 0xFFFFFFFFu) == -1, "munmap of length -1");
    p[0] = 1;
    check(p[0] == 1, "a refused munmap changes nothing");
    check(munmap(p + PAGE, PAGE) == 0 && munmap(p, PAGE) == 0 && munmap(p, PAGE) == 0, "parts without a mapping are fine");

    char* all = anonymous(REGION, RW);
    check(all != MAP_FAILED, "the whole region");
    all[REGION - 1] = 1;
    check(anonymous(PAGE, RW) == MAP_FAILED, "no free range");
    check(munmap(all + PAGE, PAGE) == 0 && anonymous(2 * PAGE, RW) == MAP_FAILED && anonymous(PAGE, RW) == all + PAGE, "a hole of one page");
    check(munmap(all, REGION) == 0, "the whole region unmapped");
}

static void fileMapping(void)
{
    int fd = open(FILE_NAME);
    unsigned char* all = mmap(NULL, 8 * PAGE, RW, MAP_PRIVATE, fd, 0);
    unsigned char* tail = mmap(NULL, 2 * PAGE, PROT_READ, MAP_PRIVATE, fd, 4 * PAGE);
    unsigned char* beyond = mmap(NULL, PAGE, PROT_READ, MAP_PRIVATE, fd, 16 * PAGE);
    check(close(fd) == 0, "close before the first touch");
    check(all != MAP_FAILED && tail != MAP_FAILED && beyond != MAP_FAILED, "file mappings");
    check(isFile(all, 0, 8 * PAGE, FILE_SIZE), "the contents, zeros past the end");
    check(isFile(tail, 4 * PAGE, 2 * PAGE, FILE_SIZE), "a mapping at an offset");
    check(isZero((char*)beyond, PAGE), "a mapping past the end of the file");

    all[0] = (unsigned char)(pattern(0) + 1);
    all[7 * PAGE] = 9;
    check(all[7 * PAGE] == 9, "a write to a file mapping");
    fd = open(FILE_NAME);
    unsigned char c = 0;
    check(read(fd, &c, 1) == 1 && c == pattern(0), "writes do not reach the file");
    check(seek(fd, 0, SEEK_END) == FILE_SIZE, "the file keeps its size");
    close(fd);

    // the kernel writes a mapping never touched before, and reads from one
    unsigned char* buffer = anonymous(2 * PAGE, RW);
    unsigned char* source = NULL;
    fd = open(FILE_NAME);
    check(read(fd, buffer + 10, PAGE) == PAGE && isFile(buffer + 10, 0, PAGE, FILE_SIZE), "read() into a mapping");
    source = mmap(NULL, PAGE, PROT_READ, MAP_PRIVATE, fd, PAGE);
    int fds[2];
    check(pipe(fds) == 0, "pipe");
    unsigned char got[100];
    check(write(fds[1], source, 100) == 100 && read(fds[0], got, 100) == 100 && isFile(got, PAGE, 100, FILE_SIZE), "write() from a mapping");
    close(fds[0]);
    close(fds[1]);
    close(fd);
    check(munmap(all, 8 * PAGE) == 0 && munmap(tail, 2 * PAGE) == 0 && munmap(beyond, PAGE) == 0, "file mappings unmapped");
    check(munmap(buffer, 2 * PAGE) == 0 && munmap(source, PAGE) == 0, "buffers unmapped");
}

// ---------------------------------------------------------------- crashes

static char* volatile target;

static void readTarget(void)
{
    volatile char c = *target;
    (void)c;
}

static void writeTarget(void)
{
    *target = 1;
}

static void runTarget(void)
{
    ((void (*)(void))target)();
}

static void readIntoTarget(void)
{
    int fd = open(FILE_NAME);
    read(fd, target, 10);
}

static void writeFromTarget(void)
{
    int fds[2];
    pipe(fds);
    write(fds[1], target, 10);
}

static void crashes(void)
{
    char* p = anonymous(3 * PAGE, RW);
    p[0] = p[PAGE] = p[2 * PAGE] = 1;
    check(munmap(p + PAGE, PAGE) == 0, "a hole");
    target = p + PAGE;
    inChild(readTarget, CRASHED, "a read of an unmapped page");
    inChild(writeTarget, CRASHED, "a write to an unmapped page");

    char* ro = anonymous(PAGE, PROT_READ);
    target = ro;
    inChild(writeTarget, CRASHED, "a first write to a read-only mapping");
    check(ro[0] == 0, "a read-only mapping can be read");
    inChild(writeTarget, CRASHED, "a write to a read-only page");
    inChild(readIntoTarget, CRASHED, "read() into a read-only mapping");

    char* none = anonymous(PAGE, PROT_NONE);
    check(none != MAP_FAILED, "a mapping without access");
    target = none;
    inChild(readTarget, CRASHED, "a read of PROT_NONE");
    inChild(writeTarget, CRASHED, "a write to PROT_NONE");
    inChild(runTarget, CRASHED, "a jump to PROT_NONE");
    inChild(writeFromTarget, CRASHED, "write() from PROT_NONE");

    // PROT_WRITE alone can be read too
    char* wo = anonymous(PAGE, PROT_WRITE);
    wo[1] = 2;
    check(wo[1] == 2 && wo[0] == 0, "a write-only mapping is readable");

    check(munmap(p, 3 * PAGE) == 0 && munmap(ro, PAGE) == 0 && munmap(none, PAGE) == 0 && munmap(wo, PAGE) == 0, "unmapped");
    target = p;
    inChild(readTarget, CRASHED, "a read after munmap");
}

// ---------------------------------------------------------------- partial munmap

// takes more frames than there are, so that what was mapped before is evicted
static void evictAll(void)
{
    char* hog = anonymous(HOG, RW);
    check(hog != MAP_FAILED, "more than RAM");
    for (int i = 0; i < HOG; i += PAGE) hog[i] = 1;
    check(munmap(hog, HOG) == 0, "the frames back");
}

static void partial(void)
{
    int size = BIG_PAGES * PAGE;
    int fd = open(BIG_FILE);
    unsigned char* p = mmap(NULL, size, RW, MAP_PRIVATE, fd, 0);
    close(fd);
    check(p != MAP_FAILED && p[0] == pattern(0), "a big file mapping");

    // front, end and middle: the pages that stay are first touched afterwards
    check(munmap(p, 5 * PAGE) == 0, "the front");
    check(munmap(p + size - 7 * PAGE, 7 * PAGE - 1) == 0, "the end");
    check(munmap(p + 20 * PAGE, 9 * PAGE) == 0, "the middle");
    check(isFile(p + 5 * PAGE, 5 * PAGE, 15 * PAGE, size), "below the hole");
    check(isFile(p + 29 * PAGE, 29 * PAGE, 28 * PAGE, size), "above the hole");
    // dropped pages of an area whose start moved come from the same place again
    evictAll();
    check(isFile(p + 5 * PAGE, 5 * PAGE, 15 * PAGE, size) && isFile(p + 29 * PAGE, 29 * PAGE, 28 * PAGE, size), "read again after eviction");
    target = (char*)p;
    inChild(readTarget, CRASHED, "the front is gone");
    target = (char*)p + 24 * PAGE;
    inChild(readTarget, CRASHED, "the middle is gone");
    target = (char*)p + size - PAGE;
    inChild(readTarget, CRASHED, "the end is gone");

    // the holes are the lowest free ranges
    unsigned char* hole = anonymous(9 * PAGE, RW);
    check(hole == p + 20 * PAGE && isZero((char*)hole, 9 * PAGE), "the hole is used again");
    // one call over three areas and the gap after them
    check(munmap(p + 10 * PAGE, 30 * PAGE) == 0, "over several areas");
    check(isFile(p + 40 * PAGE, 40 * PAGE, 17 * PAGE, size) && isFile(p + 5 * PAGE, 5 * PAGE, 5 * PAGE, size), "what stays");
    check(munmap(p, size) == 0, "the rest");
}

// ---------------------------------------------------------------- code in mappings

// position independent: nothing but registers and pc relative branches
asm(".text\n"
    ".global blobStart\n"
    ".global blobAdd\n"
    ".global blobStore\n"
    ".global blobExit\n"
    ".global blobFork\n"
    ".global blobEnd\n"
    "blobStart:\n"
    "blobAdd:\n"
    "    add a0, a0, a1\n"
    "    ret\n"
    // (value): puts it where the word behind the code says
    "blobStore:\n"
    "    lw t0, blobCell\n"
    "    sw a0, 0(t0)\n"
    "    ret\n"
    // the same as a thread entry, which cannot return: then exits with the value
    "blobExit:\n"
    "    lw t0, blobCell\n"
    "    sw a0, 0(t0)\n"
    "    li a7, 4\n" // SYS_THREAD_EXIT
    "    ecall\n"
    "blobFork:\n"
    "    li a7, 31\n" // SYS_FORK
    "    ecall\n"
    "    ret\n"
    ".balign 4\n"
    "blobCell:\n"
    "    .word 0\n"
    "blobEnd:\n");

extern char blobStart[], blobAdd[], blobStore[], blobExit[], blobFork[], blobEnd[];

#define AT(code, label) ((code) + ((label) - blobStart))

static volatile int stored = 0;

static char* loadBlob(int prot)
{
    char* code = anonymous(PAGE, prot);
    if (code == MAP_FAILED) return code;
    memcpy(code, blobStart, blobEnd - blobStart);
    // the cell the code loads from is the last word of the blob
    *(volatile int**)(code + (blobEnd - blobStart) - 4) = &stored;
    return code;
}

static void code(void)
{
    char* p = loadBlob(RWX);
    check(p != MAP_FAILED, "a mapping for code");
    check(((int (*)(int, int))AT(p, blobAdd))(2, 3) == 5, "code in a mapping runs");

    // as a thread entry, past the library's wrapper, and as a thread of its own function
    int tid = syscall(SYS_THREAD_CREATE, (int)AT(p, blobExit), 41, 0);
    check(tid > 0 && thread_join(tid) == 41 && stored == 41, "a thread that starts in a mapping");
    tid = thread_create((void (*)(void*))AT(p, blobStore), (void*)42);
    check(tid > 0 && thread_join(tid) == 0 && stored == 42, "a thread that runs in a mapping");

    sighandler_t old = signal(SIGUSR1, (sighandler_t)AT(p, blobStore));
    check(old == SIG_DFL, "a handler in a mapping");
    stored = 0;
    check(kill(getpid(), SIGUSR1) == 0 && stored == SIGUSR1, "the handler ran");
    signal(SIGUSR1, SIG_DFL);

    int pid = ((int (*)(void))AT(p, blobFork))();
    if (pid == 0) exit(((int (*)(int, int))AT(p, blobAdd))(30, 3));
    check(join(pid) == 33, "fork from code in a mapping");

    // from a file: the code itself, read on first use
    create("test42x.txt", PAGE);
    int fd = open("test42x.txt");
    check(write(fd, blobStart, blobEnd - blobStart) == blobEnd - blobStart, "code written to a file");
    char* fromFile = mmap(NULL, PAGE, PROT_READ | PROT_EXEC, MAP_PRIVATE, fd, 0);
    close(fd);
    check(((int (*)(int, int))AT(fromFile, blobAdd))(4, 4) == 8, "code from a file mapping");
    char* executeOnly = anonymous(PAGE, PROT_EXEC);
    check(signal(SIGUSR2, (sighandler_t)executeOnly) == SIG_DFL, "a handler in an execute-only mapping");
    signal(SIGUSR2, SIG_DFL);

    char* noExec = loadBlob(RW);
    check(noExec != MAP_FAILED, "a mapping without PROT_EXEC");
    target = AT(noExec, blobAdd);
    inChild(runTarget, CRASHED, "no execution without PROT_EXEC");
    check(syscall(SYS_THREAD_CREATE, (int)AT(noExec, blobExit), 1, 0) == -1, "no thread without PROT_EXEC");
    check(signal(SIGUSR2, (sighandler_t)AT(noExec, blobStore)) == SIG_ERR, "no handler without PROT_EXEC");

    check(munmap(p, PAGE) == 0, "unmap code");
    check(syscall(SYS_THREAD_CREATE, (int)AT(p, blobExit), 1, 0) == -1, "no thread in an unmapped range");
    check(signal(SIGUSR2, (sighandler_t)AT(p, blobStore)) == SIG_ERR, "no handler in an unmapped range");
    check(munmap(fromFile, PAGE) == 0 && munmap(executeOnly, PAGE) == 0 && munmap(noExec, PAGE) == 0, "unmapped");
}

// ---------------------------------------------------------------- fork and exec

static void forkAndExec(void)
{
    int fd = open(BIG_FILE);
    unsigned char* file = mmap(NULL, 8 * PAGE, RW, MAP_PRIVATE, fd, 2 * PAGE);
    close(fd);
    int* data = anonymous(4 * PAGE, RW);
    for (int i = 0; i < 4 * PAGE / 4; i++) data[i] = i;
    file[0] = 1;

    int pid = fork();
    if (pid == 0)
    {
        failures = 0;
        int same = 1;
        for (int i = 0; i < 4 * PAGE / 4; i++) same &= data[i] == i;
        check(same, "the child has the data");
        check(file[0] == 1 && isFile(file + PAGE, 3 * PAGE, 7 * PAGE, BIG_PAGES * PAGE), "and the file pages");
        for (int i = 0; i < 4 * PAGE / 4; i++) data[i] = -i;
        file[0] = 2;
        file[2 * PAGE] = 3;
        check(data[100] == -100 && file[0] == 2 && file[2 * PAGE] == 3, "the child's writes");
        check(munmap(data, 4 * PAGE) == 0 && anonymous(PAGE, RW) == (void*)data, "the child changes its mappings");
        exit(failures);
    }
    check(join(pid) == 0, "the child");
    int same = 1;
    for (int i = 0; i < 4 * PAGE / 4; i++) same &= data[i] == i;
    check(same && file[0] == 1 && file[2 * PAGE] == pattern(4 * PAGE), "the parent keeps its data");

    pid = fork();
    if (pid == 0)
    {
        exec(SELF " exec");
        exit(1);
    }
    check(join(pid) == 0, "exec drops the mappings");
    check(data[5] == 5, "and only those of the caller");
    check(munmap(file, 8 * PAGE) == 0 && munmap(data, 4 * PAGE) == 0, "unmapped");
}

// the program after exec: the whole region is free
static int afterExec(void)
{
    char* all = anonymous(REGION, RW);
    check(all != MAP_FAILED && isZero(all, 16 * PAGE), "the region is free after exec");
    return failures;
}

// ---------------------------------------------------------------- swap

static void swapping(void)
{
    int size = BIG_PAGES * PAGE;
    int fd = open(BIG_FILE);
    unsigned char* clean = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
    unsigned char* dirty = mmap(NULL, size, RW, MAP_PRIVATE, fd, 0);
    close(fd);
    check(isFile(clean, 0, size, size) && isFile(dirty, 0, size, size), "both mappings");
    for (int i = 0; i < BIG_PAGES; i++) dirty[i * PAGE + 1] = (unsigned char)i;

    int* hog = anonymous(HOG, RW);
    check(hog != MAP_FAILED, "more than RAM");
    for (int page = 0; page < HOG / PAGE; page++) hog[page * (PAGE / 4)] = hog[page * (PAGE / 4) + PAGE / 4 - 1] = page + 1;
    int same = 1;
    for (int page = 0; page < HOG / PAGE; page++) same &= hog[page * (PAGE / 4)] == page + 1 && hog[page * (PAGE / 4) + PAGE / 4 - 1] == page + 1;
    check(same, "all of it back from swap");

    check(isFile(clean, 0, size, size), "clean file pages are read again");
    int kept = 1;
    for (int i = 0; i < BIG_PAGES; i++) kept &= dirty[i * PAGE + 1] == (unsigned char)i && dirty[i * PAGE + 2] == pattern(i * PAGE + 2);
    check(kept, "written file pages keep the writes");

    // unmapped while its pages are in swap and in RAM
    check(munmap(hog, HOG) == 0 && munmap(clean, size) == 0 && munmap(dirty, size) == 0, "unmapped");
}

// only the odd pages are written: the even ones stay clean, to be dropped and rebuilt as zeros
static void rewrite(int* p, int seed)
{
    for (int i = 0; i < SHARED_PAGES; i++)
    {
        check(p[i * (PAGE / 4)] == (i % 2 ? i : 0), "a shared page before the write");
        p[i * (PAGE / 4)] = seed + i;
    }
    for (int i = 0; i < SHARED_PAGES; i++) check(p[i * (PAGE / 4)] == seed + i, "a page of its own after the write");
}

// copy-on-write of mapped pages while frames are short
static void forkUnderPressure(void)
{
    int* p = anonymous(SHARED_PAGES * PAGE, RW);
    for (int i = 0; i < SHARED_PAGES; i++)
    {
        if (i % 2) p[i * (PAGE / 4)] = i;
        else check(p[i * (PAGE / 4)] == 0, "a clean page");
    }
    int a = fork();
    if (a == 0)
    {
        failures = 0;
        rewrite(p, 1000000);
        exit(failures);
    }
    int b = fork();
    if (b == 0)
    {
        failures = 0;
        rewrite(p, 2000000);
        exit(failures);
    }
    rewrite(p, 3000000);
    check(join(a) == 0 && join(b) == 0, "the children's copies");
    check(munmap(p, SHARED_PAGES * PAGE) == 0, "unmapped");
}

static void rounds(void)
{
    int same = 1;
    char* first = NULL;
    for (int i = 0; i < ROUNDS; i++)
    {
        char* p = anonymous(16 * PAGE, RW);
        if (first == NULL) first = p;
        same &= p == first && p[0] == 0 && p[15 * PAGE] == 0;
        for (int page = 0; page < 16; page++) p[page * PAGE] = (char)(i + 1);
        same &= munmap(p, 16 * PAGE) == 0;
    }
    check(same, "1000 rounds of map, touch and unmap");
}

// ---------------------------------------------------------------- threads

static void churn(void* arg)
{
    int who = (int)arg;
    int ok = 1;
    int fd = open(BIG_FILE);
    for (int i = 0; i < 100; i++)
    {
        unsigned char* p = anonymous(8 * PAGE, RW);
        unsigned char* f = mmap(NULL, 4 * PAGE, PROT_READ, MAP_PRIVATE, fd, who * PAGE);
        ok &= p != MAP_FAILED && f != MAP_FAILED;
        if (!ok) break;
        for (int page = 0; page < 8; page++) p[page * PAGE] = (unsigned char)(who * 10 + page);
        if (i % 10 == 0) yield();
        for (int page = 0; page < 8; page++) ok &= p[page * PAGE] == (unsigned char)(who * 10 + page);
        ok &= f[3 * PAGE] == pattern((who + 3) * PAGE);
        ok &= munmap(p + 2 * PAGE, 2 * PAGE) == 0;
        ok &= p[0] == (unsigned char)(who * 10) && p[7 * PAGE] == (unsigned char)(who * 10 + 7);
        ok &= munmap(f, 4 * PAGE) == 0 && munmap(p, 8 * PAGE) == 0;
    }
    close(fd);
    thread_exit(ok);
}

static void threads(void)
{
    int a = thread_create(churn, (void*)1);
    int b = thread_create(churn, (void*)2);
    check(thread_join(a) == 1 && thread_join(b) == 1, "two threads map and unmap at once");
}

static void areaLimit(void)
{
    char* p[AREAS];
    int fd = open(FILE_NAME);
    int ok = 1;
    for (int i = 0; i < AREAS; i++)
    {
        p[i] = mmap(NULL, 3 * PAGE, RW, MAP_PRIVATE, fd, 0);
        ok &= p[i] != MAP_FAILED;
    }
    check(ok, "as many areas as the limit");
    check(anonymous(PAGE, RW) == MAP_FAILED, "no area over the limit");
    // a hole in the middle would take one more
    check(munmap(p[5] + PAGE, PAGE) == -1, "no split over the limit");
    check(p[5][PAGE] == (char)pattern(PAGE), "and nothing changed");
    check(munmap(p[5], PAGE) == 0 && munmap(p[6] + 2 * PAGE, PAGE) == 0, "cutting an end needs no area");
    check(munmap(p[7], 3 * PAGE) == 0 && munmap(p[8] + PAGE, PAGE) == 0, "one area less, then a split");
    check(anonymous(PAGE, RW) == MAP_FAILED && munmap(p[9], 3 * PAGE) == 0, "the split took the freed place");
    check(anonymous(PAGE, RW) == p[5], "the lowest hole takes the next mapping");
    check(anonymous(PAGE, RW) == MAP_FAILED, "full again");
    close(fd);
    check(munmap(p[0], (p[AREAS - 1] - p[0]) + 3 * PAGE) == 0, "all at once");
    char* q = anonymous(PAGE, RW);
    check(q == p[0], "the region is free again");
    munmap(q, PAGE);
}

// ends with mappings in place: the kernel gives them back
static void leftMapped(void)
{
    int fd = open(FILE_NAME);
    unsigned char* p = mmap(NULL, 4 * PAGE, RW, MAP_PRIVATE, fd, 0);
    char* q = anonymous(4 * PAGE, RW);
    check(p[0] == pattern(0), "mapped before the end");
    q[0] = 1;
}

int main(int argc, char** argv)
{
    if (argc > 1 && strcmp(argv[1], "exec") == 0) return afterExec();

    makeFile(FILE_NAME, FILE_SIZE);
    makeFile(BIG_FILE, BIG_PAGES * PAGE);
    anonymousMemory();
    badArguments();
    fileMapping();
    crashes();
    partial();
    code();
    forkAndExec();
    swapping();
    forkUnderPressure();
    rounds();
    threads();
    areaLimit();
    inChild(leftMapped, 0, "a child that ends with mappings");

    if (failures == 0) putstr("[Main] SUCCESS: mmap and munmap.\n");
    exit(failures);
}
