#include "user.h"

static int copy_to_output(int fd)
{
    char buf[512];
    int n;
    while ((n = read(fd, buf, sizeof(buf))) > 0)
    {
        if (write(1, buf, n) != n)
        {
            dprintf(2, "cat: write failed\n");
            return -1;
        }
    }
    return n;
}

// Prints the named files, or without names what is typed, up to Ctrl-D.
int main(int argc, char **argv)
{
    if (argc == 1)
    {
        return copy_to_output(0) < 0;
    }

    int status = 0;
    for (int i = 1; i < argc; i++)
    {
        int fd = open(argv[i], O_READ);
        if (fd < 0)
        {
            dprintf(2, "cat: cannot open %s\n", argv[i]);
            status = 1;
            continue;
        }
        if (copy_to_output(fd) < 0)
        {
            status = 1;
        }
        close(fd);
    }
    return status;
}
