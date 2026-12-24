// A thread function that returns ends only its thread, and reading through NULL kills the process.
#include "stdio.h"
#include "syscall.h"

void returning_worker(void* arg)
{
    putstr("   [Worker] Returning without thread_exit.\n");
}

int main()
{
    static int runs = 0;
    if (++runs != 1)
    {
        putstr("[Main] FAILURE: main ran again.\n");
        exit(1);
    }

    int tid = thread_create(returning_worker, 0);
    int result = thread_join(tid);
    if (tid < 0 || result != 0)
    {
        putstr("[Main] FAILURE: join failed.\n");
        return 1;
    }
    putstr("[Main] Thread joined with code 0.\n");

    putstr("[Main] Reading through NULL, the process should be killed...\n");
    volatile int* bad_ptr = (int*)0;
    int value = *bad_ptr;

    putstr("[Main] FAILURE: read through NULL returned ");
    putint(value);
    putstr("\n");
    return 0;
}
