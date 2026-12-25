#pragma once

// System call numbers, shared by the kernel and the user programs.
#define SYS_write 1
#define SYS_exit 2
#define SYS_getpid 3
#define SYS_sleep 4
#define SYS_fork 5
#define SYS_wait 6
#define SYS_read 7
#define SYS_open 8
#define SYS_close 9
#define SYS_exec 10
#define SYS_unlink 11
#define SYS_list 12
#define SYS_freepages 13

// The second argument of open.
#define O_READ 0
#define O_WRITE 1 // create the file, or empty it

// What list() tells about one directory entry.
struct fileinfo
{
    char name[28];
    uint32_t size;
};
