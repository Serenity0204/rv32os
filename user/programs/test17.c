#include "stdio.h"
#include "stdlib.h"
#include "syscall.h"

// more rounds than MAX_PROCESS (8) so process slots must be reused
#define ROUNDS 12
#define PAGE_INTS 1024

int main()
{
    putstr("[PARENT] Spawning and joining children in a loop...\n");

    // a fresh heap page per round; a double freed frame shared with a child would corrupt it
    int* pages[ROUNDS];

    for (int round = 0; round < ROUNDS; round++)
    {
        pages[round] = (int*)malloc(PAGE_INTS * sizeof(int));
        if (!pages[round])
        {
            putstr("[PARENT] FAILURE: malloc returned NULL\n");
            return 1;
        }
        for (int i = 0; i < PAGE_INTS; i++) pages[round][i] = round * 100000 + i;

        int pid = create_process("programs/test14.elf");
        if (pid < 0)
        {
            putstr("[PARENT] FAILURE: create_process failed in round ");
            putint(round);
            putstr("\n");
            return 1;
        }

        int status = 0;
        int result = join_process(pid, &status);
        if (result != 1 || status != 99)
        {
            putstr("[PARENT] FAILURE: bad join in round ");
            putint(round);
            putstr("\n");
            return 1;
        }

        // the exit code stays available to a second joiner
        status = 0;
        result = join_process(pid, &status);
        if (result != 1 || status != 99)
        {
            putstr("[PARENT] FAILURE: second join lost the exit code in round ");
            putint(round);
            putstr("\n");
            return 1;
        }

        // every page written so far must be intact
        for (int r = 0; r <= round; r++)
        {
            for (int i = 0; i < PAGE_INTS; i++)
            {
                if (pages[r][i] != r * 100000 + i)
                {
                    putstr("[PARENT] FAILURE: parent memory corrupted after round ");
                    putint(round);
                    putstr("\n");
                    return 1;
                }
            }
        }
    }

    putstr("[PARENT] SUCCESS: ");
    putint(ROUNDS);
    putstr(" children joined with exit code 99.\n");
    return 0;
}
