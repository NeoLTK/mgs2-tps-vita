// The little of a C library that the compiler and libm ask for.
#include <stddef.h>

__attribute__((optimize("no-tree-loop-distribute-patterns"))) void* memcpy(void* to, const void* from, size_t n)
{
    char*       t = to;
    const char* f = from;
    while (n--) {
        *t++ = *f++;
    }
    return to;
}

__attribute__((optimize("no-tree-loop-distribute-patterns"))) void* memset(void* to, int v, size_t n)
{
    char* t = to;
    while (n--) {
        *t++ = (char)v;
    }
    return to;
}

int* __errno(void)
{
    static int e;
    return &e;
}
