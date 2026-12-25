#include "user.h"

// Copies the named file to the console.
static void show(const char *path)
{
    int fd = open(path, O_READ);
    if (fd < 0)
    {
        printf("init: cannot open %s\n", path);
        return;
    }
    char buf[128];
    int n;
    while ((n = read(fd, buf, sizeof(buf))) > 0)
    {
        write(1, buf, n);
    }
    close(fd);
}

// A file of several blocks.
static void count_lines(const char *path)
{
    int fd = open(path, O_READ);
    char buf[1000];
    int bytes = 0;
    int lines = 0;
    int n;
    while ((n = read(fd, buf, sizeof(buf))) > 0)
    {
        bytes += n;
        for (int i = 0; i < n; i++)
        {
            lines += buf[i] == '\n';
        }
    }
    close(fd);
    printf("init: %s has %d bytes, %d lines\n", path, bytes, lines);
}

// Parent and child write through one open file, so through one offset.
static void test_shared(void)
{
    int fd = open("note", O_WRITE);
    if (fork() == 0)
    {
        write(fd, "from the child\n", 15);
        exit(0);
    }
    wait(0);
    write(fd, "from the parent\n", 16);
    close(fd);
    show("note");
}

static void run(char **argv)
{
    if (fork() == 0)
    {
        exec(argv[0], argv);
        printf("init: exec %s failed\n", argv[0]);
        exit(1);
    }
    wait(0);
}

int main(void)
{
    show("motd");
    show("nothing");
    count_lines("numbers");
    test_shared();

    char *echo[] = {"echo", "hello", "from", "exec", 0};
    run(echo);
    char *missing[] = {"nothing", 0};
    run(missing);
    char *not_a_program[] = {"motd", 0};
    run(not_a_program);
    return 0;
}
