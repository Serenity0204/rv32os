#include "syscall.h"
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
    func(arg);
    thread_exit(0);
}

int thread_create(void (*func)(void*), void* arg)
{
    return syscall(SYS_THREAD_CREATE, (int)threadStart, (int)func, (int)arg);
}

void thread_exit(int status)
{
    syscall(SYS_THREAD_EXIT, status);
    while (1);
}

int thread_join(int tid)
{
    return syscall(SYS_THREAD_JOIN, tid);
}

mutex_t mutex_create()
{
    return syscall(SYS_MUTEX_CREATE);
}

void mutex_lock(mutex_t* lock)
{
    if (lock == NULL) exit(-1);
    int status = syscall(SYS_MUTEX_LOCK, *lock);
    if (status == -1) exit(-1);
}

void mutex_unlock(mutex_t* lock)
{
    if (lock == NULL) exit(-1);
    int status = syscall(SYS_MUTEX_UNLOCK, *lock);
    if (status == -1) exit(-1);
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

unsigned int time_ms()
{
    return (unsigned int)syscall(SYS_TIME_MS);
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

int join_process(int pid, int* status)
{
    return syscall(SYS_JOIN_PROCESS, pid, (int)status);
}

int kill(int pid)
{
    return syscall(SYS_KILL, pid);
}