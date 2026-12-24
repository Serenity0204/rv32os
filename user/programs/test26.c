// Locks a mutex twice while a second thread waits for it: the kernel reports the deadlock and exits with 1.
#include "stdio.h"
#include "syscall.h"

mutex_t lock;

void waiter(void* arg)
{
    (void)arg;
    mutex_lock(&lock);
    putstr("[Waiter] FAILURE: got the mutex.\n");
}

int main()
{
    lock = mutex_create();
    mutex_lock(&lock);
    if (thread_create(waiter, (void*)0) != 1)
    {
        putstr("[Main] FAILURE: thread_create failed.\n");
        return 1;
    }

    putstr("[Main] Locking the mutex again...\n");
    mutex_lock(&lock);

    putstr("[Main] FAILURE: got the mutex twice.\n");
    return 0;
}
