#include "user.h"

// Prints the name and size of every file.
int main(void)
{
    struct fileinfo info;
    int used;
    for (int i = 0; (used = list(i, &info)) >= 0; i++)
    {
        if (used)
        {
            printf("%s %u\n", info.name, info.size);
        }
    }
    return 0;
}
