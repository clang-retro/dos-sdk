/*
 * Speed benchmark kernels. Each kernel is a small loop that is typical of
 * programs for 8-bit, 16-bit and early 32-bit computers. Compile with
 * -DKERNEL=<name> to make a program that runs one kernel. The program
 * prints a checksum, so that the compiler cannot remove the work, and so
 * that the run is checked against the expected output.
 *
 * The "null" kernel does no work. Subtract its count from the count of
 * the other kernels to get the cost of the kernel alone.
 *
 * The code is C89, so that old compilers (cc65, Open Watcom, Digital
 * Mars) can build it too. With -DBARE the file has no main and uses no
 * C library: bare.c supplies the few library functions, so that two
 * compilers are compared on the same C code.
 */
#ifdef BARE
#include "bare.h"
#else
#include <stdio.h>
#include <string.h>
#endif

#ifndef REPS
#define REPS 4
#endif

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned long u32;
typedef long i32;

static volatile int sink_reps = REPS;

/* Return the number of primes below 4096, by the sieve of Eratosthenes. */
static u32 k_sieve(void)
{
    static u8 flags[4096];
    u32 total = 0;
    unsigned i, k, count;
    int r;
    for (r = 0; r < sink_reps; r++) {
        count = 0;
        memset(flags, 1, sizeof flags);
        for (i = 2; i < sizeof flags; i++) {
            if (flags[i]) {
                count++;
                for (k = i + i; k < sizeof flags; k += i)
                    flags[k] = 0;
            }
        }
        total += count;
    }
    return total;
}

/* Return the bitwise CRC-32 of a 512-byte buffer (32-bit shifts and xor). */
static u32 k_crc32(void)
{
    static u8 buf[512];
    u32 crc = 0xFFFFFFFFUL;
    unsigned i;
    int r, b;
    for (i = 0; i < sizeof buf; i++)
        buf[i] = (u8)(i * 7 + 3);
    for (r = 0; r < sink_reps; r++)
        for (i = 0; i < sizeof buf; i++) {
            crc ^= buf[i];
            for (b = 0; b < 8; b++)
                crc = (crc >> 1) ^ (0xEDB88320UL & (0UL - (crc & 1)));
        }
    return ~crc & 0xFFFFFFFFUL;
}

/* Return a sum of 32-bit products, quotients and remainders. */
static u32 k_long(void)
{
    u32 acc = 1, i, x;
    volatile u32 seed = 123456789UL;
    int r;
    for (r = 0; r < sink_reps; r++)
        for (i = 1; i < 200; i++) {
            x = (seed * i + acc) & 0xFFFFFFFFUL;
            acc += x / (i + 3) + x % (i * 17 + 1);
            acc ^= (u32)((i32)x >> 3);
            acc &= 0xFFFFFFFFUL;
        }
    return acc;
}

/* Return a checksum after memcpy, memset, strlen and strcmp on 1 KiB. */
static u32 k_mem(void)
{
    static char a[1024], b[1024];
    u32 sum = 0;
    int r;
    for (r = 0; r < sink_reps * 4; r++) {
        memset(a, 'a' + r % 8, sizeof a - 1);
        a[sizeof a - 1] = 0;
        memcpy(b, a, sizeof a);
        b[512] = 0;
        sum += strlen(a) + strlen(b) + (strcmp(a, b) > 0);
        memmove(a + 1, a, 600);
        sum += (u8)a[300];
    }
    return sum;
}

/* Return a checksum of an insertion sort of 200 16-bit values. */
static u32 k_sort(void)
{
    static short v[200];
    u32 sum = 0;
    u16 s;
    unsigned i, j;
    short t;
    int r;
    for (r = 0; r < sink_reps; r++) {
        s = (u16)(1234 + r);
        for (i = 0; i < 200; i++) {
            s = (u16)(s * 25173u + 13849u);
            v[i] = (short)s;
        }
        for (i = 1; i < 200; i++) {
            t = v[i];
            j = i;
            while (j > 0 && v[j - 1] > t) {
                v[j] = v[j - 1];
                j--;
            }
            v[j] = t;
        }
        sum += (u32)(u16)v[0] + (u16)v[100] + (u16)v[199];
    }
    return sum;
}

/* Return a checksum of a 12x12 matrix product (16-bit in, 32-bit sums). */
static u32 k_matmul(void)
{
    static short a[12][12], b[12][12];
    static i32 c[12][12];
    u32 sum = 0;
    int i, j, k, r;
    i32 s;
    for (i = 0; i < 12; i++)
        for (j = 0; j < 12; j++) {
            a[i][j] = (short)(i * 3 - j);
            b[i][j] = (short)(j * 5 + i - 7);
        }
    for (r = 0; r < sink_reps; r++) {
        for (i = 0; i < 12; i++)
            for (j = 0; j < 12; j++) {
                s = 0;
                for (k = 0; k < 12; k++)
                    s += (i32)a[i][k] * b[k][j];
                c[i][j] = s;
            }
        sum += (u32)c[r % 12][(r * 5) % 12];
    }
    return sum & 0xFFFFFFFFUL;
}

#ifndef NO_FLOAT
/* Return a checksum of single-precision arithmetic (software float). */
static u32 k_float(void)
{
    volatile float seed = 1.25f;
    float x = seed, acc = 0.0f;
    int r, i;
    for (r = 0; r < sink_reps; r++)
        for (i = 1; i < 100; i++) {
            x = x * 1.0001f + 0.5f / (float)i;
            acc += x - (float)(int)x;
        }
    return (u32)(acc * 1000.0f);
}
#endif

#ifndef BARE
/* Return a checksum of formatted output into a buffer (sprintf). */
static u32 k_printf(void)
{
    char buf[64];
    u32 sum = 0;
    int r, n;
    for (r = 0; r < sink_reps * 8; r++) {
        n = sprintf(buf, "%d %u %ld %s %x", r, r * 3u, (long)r * 100000L,
                    "item", r * 17u);
        sum += (u32)n + (u8)buf[n - 1];
    }
    return sum;
}
#endif

struct rec { struct rec *next; int kind; int value; char name[16]; };

/* Do the work of an odd record: add its kind to its value. */
static int step_a(struct rec *p) { p->value += p->kind; return p->value; }

/* Do the work of an even record: flip bits of its value. */
static int step_b(struct rec *p) { p->value ^= 0x55; return p->value & 0xFF; }

/* Return a checksum of linked-list walks, struct copies and indirect calls. */
static u32 k_struct(void)
{
    static struct rec recs[32];
    static int (*const steps[2])(struct rec *) = { step_b, step_a };
    struct rec copy, *p;
    u32 sum = 0;
    int i, r;
    for (i = 0; i < 32; i++) {
        recs[i].next = i < 31 ? &recs[i + 1] : 0;
        recs[i].kind = i & 1;
        recs[i].value = i;
        strcpy(recs[i].name, "RECORD");
    }
    for (r = 0; r < sink_reps * 8; r++)
        for (p = recs; p; p = p->next) {
            copy = *p;
            sum += (u32)steps[copy.kind](p);
            sum += (u8)copy.name[r % 6];
        }
    return sum;
}

/* Return zero: the cost of the program without a kernel. */
static u32 k_null(void) { return 0; }

#define CAT2(a, b) a##b
#define CAT(a, b) CAT2(a, b)

#ifdef BARE
/* Return the checksum of the kernel that KERNEL names (no C library). */
u32 bench(void)
{
    return CAT(k_, KERNEL)();
}
#else
/* Run the kernel that KERNEL names and print its checksum. */
int main(void)
{
    u32 r = CAT(k_, KERNEL)();
    printf("%lu\n", (unsigned long)r);
    return 0;
}
#endif
