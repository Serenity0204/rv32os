// A child closes its stdout (and may open a file there), the next process in its pid slot still has the console.
#include "stdio.h"
#include "syscall.h"

#define FILE_NAME "test24.txt"
#define GREETING "[Check] stdout is the console.\n"

static int run(const char* commandLine, int* pid)
{
    int status = -1;
    *pid = create_process(commandLine);
    if (*pid < 0 || join_process(*pid, &status) != 1) return -1;
    return status;
}

// the file must not have received what later processes printed
static int fileUntouched()
{
    char buffer[64];
    int fd = open(FILE_NAME);
    if (fd < 0 || read(fd, buffer, sizeof(buffer)) != sizeof(buffer)) return 0;
    close(fd);
    for (int i = 0; i < (int)sizeof(buffer); i++)
    {
        if (buffer[i] != 0) return 0;
    }
    return 1;
}

int main(int argc, char** argv)
{
    if (argc > 1 && argv[1][0] == 'c') // close
    {
        return close(1) == 0 ? 7 : 1;
    }
    if (argc > 1 && argv[1][0] == 'f') // file
    {
        close(1);
        return open(FILE_NAME) == 1 ? 7 : 1;
    }
    if (argc > 1) // check: tell fails on the console and works on a file
    {
        int length = sizeof(GREETING) - 1;
        return tell(1) == -1 && write(1, GREETING, length) == length ? 7 : 1;
    }

    create(FILE_NAME, 64);
    const char* closers[2] = {"programs/test24.elf close", "programs/test24.elf file"};
    for (int i = 0; i < 2; i++)
    {
        int closer, greeter, checker;
        if (run(closers[i], &closer) != 7)
        {
            putstr("[Main] FAILURE: the child could not close stdout.\n");
            return 1;
        }
        if (run("programs/test14.elf", &greeter) != 99 || greeter != closer)
        {
            putstr("[Main] FAILURE: test14 did not run in the same pid slot.\n");
            return 1;
        }
        if (run("programs/test24.elf stdout", &checker) != 7 || checker != closer || !fileUntouched())
        {
            putstr("[Main] FAILURE: the slot did not get the console back.\n");
            return 1;
        }
    }

    putstr("[Main] SUCCESS: every process got a fresh console.\n");
    return 0;
}
