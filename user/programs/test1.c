// Returns 5! from a recursive factorial as its exit code.
#include "syscall.h"

long long factorial(int n)
{
    if (n == 0 || n == 1)
        return 1;
    return n * factorial(n - 1);
}

int main()
{
    int a = factorial(5);
    return a;
}