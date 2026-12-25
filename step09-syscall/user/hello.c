#include "user.h"

int main(void)
{
    printf("hello: my pid is %d\n", getpid());
    sleep(10);
    printf("hello: awake again\n");
    return 0;
}
