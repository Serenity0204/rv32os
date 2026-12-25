#include "syscall.h"
#include "sync.h"
#include "sysdef.h"

void exit(int code)
{
    syscall(SYS_EXIT, code);
    while (1);
}

int write(int fd, void* buf, int count)
{
    if (count < 0) return -1;
    return syscall(SYS_WRITE, fd, (int)buf, count);
}

int read(int fd, void* buf, int count)
{
    if (count < 0) return -1;
    return syscall(SYS_READ, fd, (int)buf, count);
}

// every thread starts here, so that returning from func ends the thread
static void threadStart(void (*func)(void*), void* arg)
{
    thread_self_t self;
    thread_self_init(&self);
    func(arg);
    thread_exit(0);
}

int thread_create(void (*func)(void*), void* arg)
{
    return syscall(SYS_THREAD_CREATE, (int)threadStart, (int)func, (int)arg);
}

void thread_exit(int status)
{
    thread_release_locks();
    syscall(SYS_THREAD_EXIT, status);
    while (1);
}

int thread_join(int tid)
{
    return syscall(SYS_THREAD_JOIN, tid);
}

int open(const char* filename)
{
    return syscall(SYS_OPEN, (int)filename);
}

int close(int fd)
{
    return syscall(SYS_CLOSE, fd);
}

int create(const char* filename, int sizeBytes)
{
    if (sizeBytes <= 0) return -1;
    return syscall(SYS_CREATE, (int)filename, sizeBytes);
}

int seek(int fd, int offset, int whence)
{
    return syscall(SYS_SEEK, fd, offset, whence);
}

int tell(int fd)
{
    return syscall(SYS_TELL, fd);
}

int dup2(int oldFd, int newFd)
{
    return syscall(SYS_DUP2, oldFd, newFd);
}

unsigned int time_ms()
{
    return (unsigned int)syscall(SYS_TIME_MS);
}

void sleep_ms(unsigned int ms)
{
    syscall(SYS_SLEEP, (int)ms);
}

void yield(void)
{
    syscall(SYS_YIELD);
}

int nice(int inc)
{
    return syscall(SYS_NICE, inc);
}

int fb_info(int* wh)
{
    return syscall(SYS_FB_INFO, (int)wh);
}

int fb_present(const void* buf, int len)
{
    if (len < 0) return -1;
    return syscall(SYS_FB_PRESENT, (int)buf, len);
}

int key_poll(void)
{
    return syscall(SYS_KEY_POLL);
}

void* sbrk(int increment)
{
    return (void*)syscall(SYS_SBRK, increment);
}

int create_process(const char* filename)
{
    return syscall(SYS_CREATE_PROCESS, (int)filename);
}

int create_process_io(const char* commandLine, int in, int out)
{
    return syscall(SYS_CREATE_PROCESS_IO, (int)commandLine, in, out);
}

int pipe(int fds[2])
{
    return syscall(SYS_PIPE, (int)fds);
}

int fork(void)
{
    return syscall(SYS_FORK);
}

int getpid(void)
{
    return syscall(SYS_GETPID);
}

int exec(const char* commandLine)
{
    return syscall(SYS_EXEC, (int)commandLine);
}

int join_process(int pid, int* status)
{
    return syscall(SYS_JOIN_PROCESS, pid, (int)status);
}

int kill(int pid, int signum)
{
    return syscall(SYS_KILL, pid, signum);
}

// in start.S: where a handler returns to
void sigreturnTrampoline(void);

sighandler_t signal(int signum, sighandler_t handler)
{
    return (sighandler_t)syscall(SYS_SIGNAL, signum, (int)handler, (int)sigreturnTrampoline);
}

void* shm_map(const char* name, unsigned int size)
{
    return (void*)syscall(SYS_SHM_MAP, (int)name, (int)size);
}

int shm_unmap(void* addr)
{
    return syscall(SYS_SHM_UNMAP, (int)addr);
}

void* mmap(void* addr, unsigned int length, int prot, int flags, int fd, int offset)
{
    return (void*)syscall(SYS_MMAP, (int)addr, (int)length, prot, flags, fd, offset);
}

int munmap(void* addr, unsigned int length)
{
    return syscall(SYS_MUNMAP, (int)addr, (int)length);
}

int futex_wait(int* addr, int expected)
{
    return syscall(SYS_FUTEX_WAIT, (int)addr, expected);
}

int futex_wake(int* addr, int count)
{
    return syscall(SYS_FUTEX_WAKE, (int)addr, count);
}