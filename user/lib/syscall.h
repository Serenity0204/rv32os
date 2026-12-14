#ifndef SYSCALL_H
#define SYSCALL_H

// System Call IDs
#define SYS_EXIT 0
#define SYS_WRITE 1
#define SYS_READ 2

#define SYS_THREAD_CREATE 3
#define SYS_THREAD_EXIT 4
#define SYS_THREAD_JOIN 5

#define SYS_MUTEX_CREATE 6
#define SYS_MUTEX_LOCK 7
#define SYS_MUTEX_UNLOCK 8

#define SYS_OPEN 9
#define SYS_CLOSE 10
#define SYS_CREATE 11
#define SYS_SBRK 12

#define SYS_CREATE_PROCESS 13
#define SYS_JOIN_PROCESS 14

#define SYS_SEEK 15
#define SYS_TELL 16
#define SYS_TIME_MS 17

#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

// mutex id
typedef int mutex_t;

void exit(int code);
int write(int fd, void* buf, int count);
int read(int fd, void* buf, int count);

// threads related syscall
int thread_create(void (*func)(void*), void* arg);
void thread_exit(int status);
int thread_join(int tid);

mutex_t mutex_create();
void mutex_lock(mutex_t* lock);
void mutex_unlock(mutex_t* lock);

// file related
int open(const char* filename);
int close(int fd);
int create(const char* filename, int sizeBytes);
int seek(int fd, int offset, int whence);
int tell(int fd);

// wall clock (milliseconds, wraps roughly every 49 days)
unsigned int time_ms();

// heap memory related
void* sbrk(int increment);
void* malloc(int size);
void free(void*);

int create_process(const char* filename);
int join_process(int pid, int* status);
#endif