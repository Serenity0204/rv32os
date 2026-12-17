// Prints its argc and argv to check command-line arguments.
#include "stdio.h"

int main(int argc, char** argv)
{
    printf("argc=%d\n", argc);
    for (int i = 0; i < argc; i++) printf("argv[%d]=%s\n", i, argv[i]);
    return argc;
}
