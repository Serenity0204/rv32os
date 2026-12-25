#include "user.h"

int main(void)
{
    for (int i = 1; i <= 3; i++)
    {
        sleep(20);
        printf("sleeper: %d\n", i);
    }
    return 7;
}
