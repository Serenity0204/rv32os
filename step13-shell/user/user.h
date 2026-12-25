#pragma once

#include <stdarg.h>
#include <stdint.h>

#include "../syscall.h"

// ulib.c
int write(int fd, const void *buf, uint32_t n);
int read(int fd, void *buf, uint32_t n); // 0 means end of input
int open(const char *path, int mode); // O_READ or O_WRITE
int close(int fd);
int exec(const char *path, char **argv); // returns only if it fails
int unlink(const char *path);
int list(int i, struct fileinfo *info); // 1: used, 0: free, -1: no entry i
int freepages(void);
int strcmp(const char *a, const char *b);
__attribute__((noreturn)) void exit(int status);
int getpid(void);
int sleep(uint32_t ticks); // one tick is 10 ms
int fork(void);            // 0 in the child, the child's pid in the parent
int wait(int *status);     // pid of a child that exited, -1 if there is none

// printf.c
void printf(const char *fmt, ...);
void dprintf(int fd, const char *fmt, ...); // errors go to fd 2
