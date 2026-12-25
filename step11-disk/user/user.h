#pragma once

#include <stdarg.h>
#include <stdint.h>

#include "../syscall.h"

// ulib.c
int write(int fd, const void *buf, uint32_t n);
int read(int fd, void *buf, uint32_t n); // 0 means end of input
int readblock(uint32_t block, void *buf, uint32_t n);
__attribute__((noreturn)) void exit(int status);
int getpid(void);
int sleep(uint32_t ticks); // one tick is 10 ms
int fork(void);            // 0 in the child, the child's pid in the parent
int wait(int *status);     // pid of a child that exited, -1 if there is none

// printf.c
void printf(const char *fmt, ...);
