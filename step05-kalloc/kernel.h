#pragma once

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

// uart.c
void uart_putc(char c);
void uart_puts(const char *s);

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

// timer.c
#define TICK_HZ 100
extern volatile uint32_t ticks; // timer interrupts since boot
void timer_init(void);
void timer_intr(void);

// string.c
void *memset(void *dst, int c, size_t n);
void *memcpy(void *dst, const void *src, size_t n);

// kalloc.c
#define PAGE_SIZE 4096
#define RAM_END 0x88000000 // 128 MB of RAM from 0x80000000 (-m 128M)
void kalloc_init(void);
void *kalloc(void);    // one zeroed page, or 0 when memory is full
void kfree(void *page);
uint32_t free_pages(void);

// power.c
__attribute__((noreturn)) void shutdown(int code);
