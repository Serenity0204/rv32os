#include "user.h"

static int x = 1;

// Waits for one child and says how it ended.
static void reap(void)
{
    int status = 0;
    int pid = wait(&status);
    printf("init: wait returned pid %d, status %d\n", pid, status);
}

// One function returns twice, and each process has its own memory.
static void test_fork(void)
{
    if (fork() == 0)
    {
        x = 2;
        printf("child: my pid is %d, x = %d\n", getpid(), x);
        exit(7);
    }
    reap();
    printf("init: my x is still %d\n", x);
}

// A child that exits before its own child leaves an orphan.
static void test_orphan(void)
{
    if (fork() == 0)
    {
        if (fork() == 0)
        {
            sleep(10);
            printf("orphan: my parent is gone\n");
            exit(3);
        }
        exit(0);
    }
    reap(); // our child
    reap(); // the orphan, now our child too
}

static void test_bad_pointer(void)
{
    if (fork() == 0)
    {
        exit(5);
    }
    printf("init: wait(kernel address) returned %d\n", wait((int *)0x80000000));
    reap(); // the child is still there
}

// Fork until the kernel refuses.
static void test_limit(void)
{
    int n = 0;
    int pid;
    while ((pid = fork()) > 0)
    {
        n++;
    }
    if (pid == 0)
    {
        exit(0);
    }
    printf("init: fork returned -1 after %d children\n", n);

    while (wait(0) > 0)
    {
    }
    printf("init: wait without children returned %d\n", wait(0));
}

int main(void)
{
    test_fork();
    test_orphan();
    test_bad_pointer();
    test_limit();
    return 0;
}
