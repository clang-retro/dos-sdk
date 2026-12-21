/*
 * Simple C library functions for the bare kernels. Both compilers build
 * this same C code, so a bare run compares the code that each compiler
 * makes, not the quality of each C library.
 */
#include "bare.h"

/* Fill n bytes at d with c. */
void *memset(void *d, int c, size_t n)
{
    unsigned char *p = d;
    while (n--)
        *p++ = (unsigned char)c;
    return d;
}

/* Copy n bytes from s to d. The areas must not overlap. */
void *memcpy(void *d, const void *s, size_t n)
{
    unsigned char *p = d;
    const unsigned char *q = s;
    while (n--)
        *p++ = *q++;
    return d;
}

/* Copy n bytes from s to d. The areas can overlap. */
void *memmove(void *d, const void *s, size_t n)
{
    unsigned char *p = d;
    const unsigned char *q = s;
    if (p < q)
        while (n--)
            *p++ = *q++;
    else
        while (n--)
            p[n] = q[n];
    return d;
}

/* Return the length of the string s. */
size_t strlen(const char *s)
{
    const char *p = s;
    while (*p)
        p++;
    return (size_t)(p - s);
}

/* Compare the strings a and b. */
int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return (unsigned char)*a - (unsigned char)*b;
}

/* Copy the string s to d. */
char *strcpy(char *d, const char *s)
{
    char *p = d;
    while ((*p++ = *s++))
        ;
    return d;
}
