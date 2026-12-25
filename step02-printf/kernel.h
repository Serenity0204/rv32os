#pragma once

#include <stdarg.h>
#include <stdint.h>

// uart.c
void uart_putc(char c);
void uart_puts(const char *s);

// printf.c
void kprintf(const char *fmt, ...);
__attribute__((noreturn)) void panic_at(const char *file, int line, const char *fmt, ...);

#define panic(...) panic_at(__FILE__, __LINE__, __VA_ARGS__)
#define assert(cond) ((cond) ? (void)0 : panic("assertion failed: %s", #cond))

// power.c
__attribute__((noreturn)) void shutdown(int code);
