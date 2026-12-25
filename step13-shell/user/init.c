#include "user.h"

// The first process: runs the shell. When the shell exits, init exits, and the
// kernel powers the machine off.
int main(void)
{
    int shell = fork();
    if (shell == 0)
    {
        char *argv[] = {"sh", 0};
        exec("sh", argv);
        dprintf(2, "init: cannot run sh\n");
        exit(1);
    }

    // Orphans become our children, so there may be others to wait for.
    int pid;
    while ((pid = wait(0)) > 0 && pid != shell)
    {
    }
    return 0;
}
