#pragma once

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#include "fs.h"
#include "syscall.h"

// uart.c
#define UART_IRQ 10 // its interrupt number at the PLIC
void uart_init(void);
void uart_putc(char c);
void uart_puts(const char *s);
void uart_intr(void);

// console.c
void console_input(char c);
int console_read(uint32_t *pagetable, uint32_t dst, uint32_t n);

// plic.c
void plic_init(void);
void plic_enable(int irq);
void plic_intr(void);

// virtio.c
#define DISK_BLOCK 4096
extern int virtio_irq;
void virtio_init(void);
int disk_rw(uint32_t block, void *buf, int write); // 0, or -1 on error
void virtio_intr(void);

// printf.c
void kprintf(const char *fmt, ...);
__attribute__((noreturn)) void panic_at(const char *file, int line, const char *fmt, ...);

#define panic(...) panic_at(__FILE__, __LINE__, __VA_ARGS__)
#define assert(cond) ((cond) ? (void)0 : panic("assertion failed: %s", #cond))

// trap.c
// Registers of the interrupted code, in the order trap.S stores them.
struct trapframe
{
    uint32_t ra, sp, gp, tp;
    uint32_t t0, t1, t2;
    uint32_t s0, s1;
    uint32_t a0, a1, a2, a3, a4, a5, a6, a7;
    uint32_t s2, s3, s4, s5, s6, s7, s8, s9, s10, s11;
    uint32_t t3, t4, t5, t6;
    uint32_t mepc;    // where to continue
    uint32_t mstatus; // interrupt enable and previous privilege mode
    uint32_t pad[3];  // sp must stay a multiple of 16
};
_Static_assert(sizeof(struct trapframe) == 144, "trap.S assumes this size");

void trap_init(void);
void trap_handler(struct trapframe *tf);
__attribute__((noreturn)) void trap_return(struct trapframe *tf); // trap.S

// timer.c
#define TICK_HZ 100
extern volatile uint32_t ticks; // timer interrupts since boot
void timer_init(void);
void timer_intr(void);

// string.c
void *memset(void *dst, int c, size_t n);
void *memcpy(void *dst, const void *src, size_t n);
size_t strlen(const char *s);
int strncmp(const char *a, const char *b, size_t n);

// kalloc.c
#define PAGE_SIZE 4096
#define RAM_END 0x88000000 // 128 MB of RAM from 0x80000000 (-m 128M)
void kalloc_init(void);
void *kalloc(void);    // one zeroed page, or 0 when memory is full
void kfree(void *page);
uint32_t free_pages(void);

// vm.c (Sv32 page tables)
#define PTE_V (1u << 0) // valid
#define PTE_R (1u << 1) // may read
#define PTE_W (1u << 2) // may write
#define PTE_X (1u << 3) // may execute
#define PTE_U (1u << 4) // U-mode may use it
#define PTE_A (1u << 6) // accessed
#define PTE_D (1u << 7) // dirty (written)

// Where things are in a user address space.
#define USER_BASE 0x00010000      // code starts here
#define USER_STACK_TOP 0x00400000 // the stack grows down from here
#define USER_STACK_PAGES 2

void vm_init(void);        // lets U-mode use memory at all (PMP)
uint32_t *vm_create(void); // an empty page table, or 0
int vm_map(uint32_t *pagetable, uint32_t va, uint32_t pa, uint32_t perm);
uint32_t vm_translate(uint32_t *pagetable, uint32_t va, uint32_t perm);
void vm_free(uint32_t *pagetable);
int vm_copy(uint32_t *from, uint32_t *to); // for fork
int copy_from_user(uint32_t *pagetable, void *dst, uint32_t src, uint32_t n);
int copy_to_user(uint32_t *pagetable, uint32_t dst, const void *src, uint32_t n);
// Returns the length of the string, -1 if it is bad or does not fit in max.
int copy_str_from_user(uint32_t *pagetable, char *dst, uint32_t src, uint32_t max);

// fs.c (the on-disk format is in fs.h)
void fs_lock(void);
void fs_unlock(void);
int fs_init(void);
int fs_lookup(const char *name);
int fs_create(const char *name);
int fs_truncate(int ino);
int fs_unlink(int ino);
int fs_stat(int ino, struct fileinfo *info); // 1, or 0 if the entry is free
int fs_read(int ino, void *buf, uint32_t off, uint32_t n);
int fs_write(int ino, const void *buf, uint32_t off, uint32_t n);
int prog_read(int ino, void *buf, uint32_t off, uint32_t n);

// elf.c
int elf_load(uint32_t *pagetable, int ino, uint32_t *entry);

// file.c
enum filetype
{
    FILE_CONSOLE,
    FILE_DISK,
};

struct file
{
    enum filetype type;
    int ref; // how many descriptors point here
    int readable, writable;
    int ino;      // FILE_DISK: which file
    uint32_t off; // FILE_DISK: where the next read or write goes
};

struct file *file_alloc(void);
struct file *file_dup(struct file *f);
void file_close(struct file *f);
int file_in_use(int ino); // is the disk file open anywhere?
int file_read(struct file *f, uint32_t addr, uint32_t n);
int file_write(struct file *f, uint32_t addr, uint32_t n);

// syscall.c
void syscall(struct trapframe *tf);

// switch.S
// The registers a function call must preserve. swtch saves and restores them.
struct context
{
    uint32_t ra, sp;
    uint32_t s0, s1, s2, s3, s4, s5, s6, s7, s8, s9, s10, s11;
};
void swtch(struct context *from, struct context *to);

// proc.c
#define NPROC 16
#define NOFILE 8  // open files per process
#define MAXARG 16 // arguments of exec

enum procstate
{
    UNUSED,
    RUNNABLE,
    RUNNING,
    SLEEPING, // waiting for wakeup()
    ZOMBIE, // exited, its parent has not called wait yet
};

struct proc
{
    enum procstate state;
    int pid;
    uint8_t *kstack;        // one page
    struct context context; // where swtch continues it in the kernel
    uint32_t *pagetable;    // its user memory
    struct trapframe *tf;   // its user registers, at the top of kstack
    void *chan;             // what a SLEEPING process waits for
    struct proc *parent;    // who will wait for it
    int status;             // what it passed to exit
    struct file *ofile[NOFILE]; // the index is the file descriptor
};

extern struct proc *current; // the running process, 0 in the scheduler

int proc_create(int ino);                         // returns the pid, or -1
int proc_fork(void);                              // returns the child's pid, or -1
int proc_wait(uint32_t status_addr);              // returns a child's pid, or -1
int proc_exec(int ino, int argc, char **argv);    // returns argc, or -1
void scheduler(void);                             // returns when init exits
void yield(void);
void sleep(void *chan);
void wakeup(void *chan);
__attribute__((noreturn)) void proc_exit(int status);

// power.c
__attribute__((noreturn)) void shutdown(int code);
