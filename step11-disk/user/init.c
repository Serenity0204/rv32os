#include "user.h"

// Is this the text the Makefile put into block i?
static int has_block(const char *text, int i)
{
    const char *expected = "this is block ";
    while (*expected != '\0')
    {
        if (*text++ != *expected++)
        {
            return 0;
        }
    }
    return *text == '0' + i;
}

static void test_disk(void)
{
    char buf[32];
    printf("init: reading block 100000 returned %d\n", readblock(100000, buf, sizeof(buf)));

    // Three processes want the disk at the same time.
    for (int i = 1; i <= 3; i++)
    {
        if (fork() == 0)
        {
            int ok = readblock(i, buf, sizeof(buf)) == 0 && has_block(buf, i);
            exit(ok);
        }
    }
    int good = 0;
    int status;
    while (wait(&status) > 0)
    {
        good += status;
    }
    printf("init: %d children read their own block\n", good);
}

static void echo_lines(void)
{
    printf("init: type lines, Ctrl-D ends\n");
    char line[16]; // small: a long line takes several reads
    int n;
    while ((n = read(0, line, sizeof(line) - 1)) > 0)
    {
        line[n] = '\0';
        printf("init: read %d bytes: %s%s", n, line, line[n - 1] == '\n' ? "" : "\n");
    }
    printf("init: end of input\n");
}

int main(void)
{
    test_disk();
    echo_lines();
    return 0;
}
