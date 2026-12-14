#ifndef SYS_STAT_H
#define SYS_STAT_H

#define S_IFMT 0170000
#define S_IFDIR 0040000
#define S_IFREG 0100000

struct stat
{
    int st_size;
    int st_mode;
};

int mkdir(const char* path, unsigned int mode);
int stat(const char* path, struct stat* buf);

#endif
