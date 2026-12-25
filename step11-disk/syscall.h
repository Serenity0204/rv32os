#pragma once

// System call numbers, shared by the kernel and the user programs.
#define SYS_write 1
#define SYS_exit 2
#define SYS_getpid 3
#define SYS_sleep 4
#define SYS_fork 5
#define SYS_wait 6
#define SYS_read 7
#define SYS_readblock 8 // only until there are files
