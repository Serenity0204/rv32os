#ifndef SYSCALL_H
#define SYSCALL_H

// System Call IDs
#define SYS_EXIT 0
#define SYS_WRITE 1
#define SYS_READ 2

#define SYS_THREAD_CREATE 3
#define SYS_THREAD_EXIT 4
#define SYS_THREAD_JOIN 5

#define SYS_OPEN 9
#define SYS_CLOSE 10
#define SYS_CREATE 11
#define SYS_SBRK 12

#define SYS_CREATE_PROCESS 13
#define SYS_JOIN_PROCESS 14

#define SYS_SEEK 15
#define SYS_TELL 16
#define SYS_TIME_MS 17
#define SYS_FB_INFO 18
#define SYS_FB_PRESENT 19
#define SYS_KEY_POLL 20
#define SYS_KILL 21
#define SYS_FUTEX_WAIT 22
#define SYS_FUTEX_WAKE 23
#define SYS_SLEEP 24
#define SYS_YIELD 25
#define SYS_PIPE 26
#define SYS_CREATE_PROCESS_IO 27
#define SYS_SHM_MAP 28
#define SYS_SHM_UNMAP 29
#define SYS_NICE 30
#define SYS_FORK 31
#define SYS_GETPID 32
#define SYS_EXEC 33
#define SYS_DUP2 34
#define SYS_SIGNAL 35
#define SYS_SIGRETURN 36
#define SYS_MMAP 37
#define SYS_MUNMAP 38

#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

// mutex handle (sync.c)
typedef int mutex_t;

void exit(int code);
int write(int fd, void* buf, int count);
int read(int fd, void* buf, int count);

// threads related syscall
int thread_create(void (*func)(void*), void* arg);
void thread_exit(int status);
int thread_join(int tid);

// -1 when there is no memory or too many of them; lock and unlock end the process on a bad handle
mutex_t mutex_create();
void mutex_lock(mutex_t* lock);
void mutex_unlock(mutex_t* lock);

// file related
int open(const char* filename);
int close(int fd);
int create(const char* filename, int sizeBytes);
int seek(int fd, int offset, int whence);
int tell(int fd);
// newFd gets the open file of oldFd (one position), what was open there is closed; returns newFd, -1 on a bad fd
int dup2(int oldFd, int newFd);

// wall clock (milliseconds, wraps roughly every 49 days)
unsigned int time_ms();
// sleeps for at least ms of wall clock time, 0 is yield()
void sleep_ms(unsigned int ms);
// lets the next ready thread run
void yield(void);
// adds inc to the process's nice value, clamped to -20..19, and returns it: a lower one gets more CPU
int nice(int inc);

// framebuffer (320x200 XRGB8888): fb_info writes {width, height}, fb_present copies len bytes of pixels and shows the frame
int fb_info(int* wh);
int fb_present(const void* buf, int len);

// keyboard: the next event (bit 8 pressed, low byte key code), -1 when none is queued
int key_poll(void);
// SYSCALL_NO_KEYS: for code that brings its own KEY_* names (Doom)
#ifndef SYSCALL_NO_KEYS
#define KEY_EVENT_PRESSED 0x100
#define KEY_BACKSPACE 8
#define KEY_TAB 9
#define KEY_ENTER 13
#define KEY_ESCAPE 27
#define KEY_UP 0x80
#define KEY_DOWN 0x81
#define KEY_LEFT 0x82
#define KEY_RIGHT 0x83
#define KEY_CTRL 0x84
#define KEY_SHIFT 0x85
#define KEY_ALT 0x86
#define KEY_F1 0x90
#define KEY_F2 0x91
#define KEY_F3 0x92
#define KEY_F4 0x93
#define KEY_F5 0x94
#define KEY_F6 0x95
#define KEY_F7 0x96
#define KEY_F8 0x97
#define KEY_F9 0x98
#define KEY_F10 0x99
#define KEY_F11 0x9A
#define KEY_F12 0x9B
#endif

// heap memory related
void* sbrk(int increment);
void* malloc(int size);
void free(void*);

int create_process(const char* filename);
int join_process(int pid, int* status);
// copy-on-write copy of this process with the main thread only: 0 in the child, its pid in the parent, -1 from another thread or without a slot
int fork(void);
int getpid(void);
// replaces this program, keeping pid and fds: returns only on failure, -1; only for the main thread with no other alive
int exec(const char* commandLine);
// like create_process, the child's fd 0 and 1 are the caller's in and out, -1 keeps the console
int create_process_io(const char* commandLine, int in, int out);
// fds[0] reads what is written to fds[1]; -1 when there are too many pipes
int pipe(int fds[2]);
// signals are 1..31
#define SIGINT 2
#define SIGKILL 9
#define SIGUSR1 10
#define SIGUSR2 12
#define SIGTERM 15

typedef void (*sighandler_t)(int);
#define SIG_DFL ((sighandler_t)0)
#define SIG_IGN ((sighandler_t)1)
#define SIG_ERR ((sighandler_t)-1)

// sets what a signal does to this process and returns the old setting; SIG_ERR for SIGKILL or a bad argument
sighandler_t signal(int signum, sighandler_t handler);
// SIG_DFL (and SIGKILL always) ends the process, join_process then reports 128 + signum; -1 for a bad pid or signal
int kill(int pid, int signum);

// maps the named shared object, zeroed when it is new: NULL when size is 0 or over 1 MB, the object has another
// size in pages, or there are too many or too much. it goes away with the last process that maps it
void* shm_map(const char* name, unsigned int size);
int shm_unmap(void* addr);

#define PROT_NONE 0
#define PROT_READ 1
#define PROT_WRITE 2
#define PROT_EXEC 4
#define MAP_SHARED 1
#define MAP_PRIVATE 2
#define MAP_FIXED 0x10
#define MAP_ANONYMOUS 0x20
#define MAP_FAILED ((void*)-1)

// private memory, zeroed or read from a disk file from the page aligned offset on; writes never reach the file.
// MAP_PRIVATE is required, addr is ignored. MAP_FAILED on a bad argument or without room
void* mmap(void* addr, unsigned int length, int prot, int flags, int fd, int offset);
// unmaps the pages of the range, whatever is mapped there; -1 on a bad range
int munmap(void* addr, unsigned int length);

// sleeps while *addr is expected: 0 when woken, -1 when the value differs or addr is not aligned
int futex_wait(int* addr, int expected);
// wakes at most count threads that sleep on addr, returns how many
int futex_wake(int* addr, int count);
#endif