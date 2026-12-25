#pragma once

#include <stdarg.h>
#include <stdint.h>

#include "../syscall.h"

// ulib.c
int write(int fd, const void *buf, uint32_t n);
__attribute__((noreturn)) void exit(int status);
int getpid(void);
int sleep(uint32_t ticks); // one tick is 10 ms

// printf.c
void printf(const char *fmt, ...);
