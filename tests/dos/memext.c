/*
 * Tests <xms.h> and <ems.h>. The test runs in DOSBox, which has an XMS
 * driver and an EMS manager. It prints "PASS memext" when all checks pass.
 * It builds for all 16-bit memory models and for 32-bit DOS.
 */

#include <ems.h>
#include <stdio.h>
#include <string.h>
#include <xms.h>
#ifdef __DPMI__
#include <dpmi.h>
#define FAR
#else
#define FAR __far
#endif

static int failures;

/* Records a failed check and prints it. */
static void
check(int ok, const char *what, int err)
{
    if (!ok) {
        failures++;
        printf("FAIL %s (error %02X)\n", what, err);
    }
}

/* Fills buf with a pattern that depends on seed. */
static void
fill(unsigned char *buf, unsigned n, unsigned seed)
{
    for (unsigned i = 0; i < n; i++)
        buf[i] = (unsigned char)(i * 7 + seed);
}

static unsigned char a[1000], b[1000];

/* Tests the XMS functions: allocate, copy (also odd lengths and
 * offsets), lock, unlock, resize and free. */
static void
test_xms(void)
{
    int err = xms_init();
    check(err == 0, "xms_init", err);
    if (err)
        return;
    printf("XMS %X.%02X, revision %X.%02X, HMA %d\n", xms_version() >> 8,
           xms_version() & 0xff, xms_driver_revision() >> 8, xms_driver_revision() & 0xff,
           xms_hma_exists());

    unsigned long largest, total;
    err = xms_query_free(&largest, &total);
    check(err == 0 && largest >= 64, "xms_query_free", err);
    printf("XMS free: largest %lu KiB, total %lu KiB\n", largest, total);

    xms_handle_t h;
    err = xms_alloc(64, &h);
    check(err == 0, "xms_alloc", err);
    if (err)
        return;

    fill(a, sizeof a, 1);
    err = xms_copy_to(h, 0, a, sizeof a);
    check(err == 0, "xms_copy_to", err);
    memset(b, 0, sizeof b);
    err = xms_copy_from(b, h, 0, sizeof b);
    check(err == 0 && memcmp(a, b, sizeof a) == 0, "xms_copy_from", err);

    /* Odd offset and odd length, near the end of the block. */
    fill(a, 333, 9);
    err = xms_copy_to(h, 65536UL - 333, a, 333);
    check(err == 0, "xms_copy_to odd", err);
    memset(b, 0, sizeof b);
    err = xms_copy_from(b, h, 65536UL - 334, 334);
    check(err == 0 && memcmp(a, b + 1, 333) == 0, "xms_copy_from odd", err);

    /* A large copy: more than one chunk. */
    static unsigned char big[9000], big2[9000];
    fill(big, sizeof big, 3);
    err = xms_copy_to(h, 1001, big, sizeof big);
    memset(big2, 0, sizeof big2);
    if (!err)
        err = xms_copy_from(big2, h, 1001, sizeof big2);
    check(err == 0 && memcmp(big, big2, sizeof big) == 0, "xms big copy", err);

    unsigned long phys = 0;
    err = xms_lock(h, &phys);
    check(err == 0 && phys >= 0x100000UL, "xms_lock", err);
    printf("XMS block at physical %08lX\n", phys);

    unsigned      locks = 0, handles = 0;
    unsigned long kb = 0;
    err = xms_handle_info(h, &locks, &handles, &kb);
    check(err == 0 && locks == 1 && kb == 64, "xms_handle_info", err);

#ifdef __DPMI__
    /* Map the locked block and read it as memory. */
    __dpmi_meminfo mi = { 0, 65536, phys };
    if (__dpmi_physical_address_mapping(&mi) == 0) {
        const unsigned char *p = (const unsigned char *)mi.address;
        fill(a, sizeof a, 1);
        check(memcmp(p, a, 16) == 0, "mapped XMS block", 0);
        __dpmi_free_physical_address_mapping(&mi);
    } else {
        check(0, "__dpmi_physical_address_mapping", __dpmi_error);
    }
#endif

    err = xms_unlock(h);
    check(err == 0, "xms_unlock", err);
    err = xms_realloc(h, 128);
    check(err == 0, "xms_realloc", err);
    err = xms_handle_info(h, &locks, &handles, &kb);
    check(err == 0 && locks == 0 && kb == 128, "xms_handle_info after realloc", err);
    err = xms_free(h);
    check(err == 0, "xms_free", err);
    err = xms_free(h);
    check(err == XMS_E_HANDLE, "xms_free of a free handle", err);
    check(strcmp(xms_strerror(XMS_E_HANDLE), "handle not valid") == 0, "xms_strerror", 0);
}

/* Tests the EMS functions: allocate, map, write and read through the page
 * frame, save and restore the map, resize and free. */
static void
test_ems(void)
{
    int err = ems_init();
    check(err == 0, "ems_init", err);
    if (err)
        return;
    unsigned seg = 0, freep = 0, total = 0;
    err = ems_frame_segment(&seg);
    check(err == 0 && seg >= 0xA000, "ems_frame_segment", err);
    err = ems_query_free(&freep, &total);
    check(err == 0 && freep >= 4, "ems_query_free", err);
    printf("EMS %X.%X, frame %04X, %u of %u pages free\n", ems_version() >> 4,
           ems_version() & 15, seg, freep, total);

    ems_handle_t h;
    err = ems_alloc(4, &h);
    check(err == 0, "ems_alloc", err);
    if (err)
        return;
    /* Write a different value in each logical page through physical page 0. */
    for (unsigned i = 0; i < 4; i++) {
        err = ems_map(h, 0, i);
        check(err == 0, "ems_map", err);
        ems_ptr_t p = ems_frame(0);
        ((unsigned char FAR *)p)[0] = (unsigned char)(0x40 + i);
        ((unsigned char FAR *)p)[EMS_PAGE_SIZE - 1] = (unsigned char)(0x80 + i);
    }
    /* Read them back through all four physical pages. */
    for (unsigned i = 0; i < 4; i++) {
        err = ems_map(h, 3 - i, i);
        check(err == 0, "ems_map 2", err);
    }
    for (unsigned i = 0; i < 4; i++) {
        const unsigned char FAR *p = (const unsigned char FAR *)ems_frame(3 - i);
        check(p[0] == 0x40 + i && p[EMS_PAGE_SIZE - 1] == 0x80 + i, "EMS page data", 0);
    }
    unsigned pages = 0;
    err = ems_handle_pages(h, &pages);
    check(err == 0 && pages == 4, "ems_handle_pages", err);
    err = ems_save_map(h);
    check(err == 0, "ems_save_map", err);
    err = ems_restore_map(h);
    check(err == 0, "ems_restore_map", err);
    if (ems_version() >= 0x40) {
        err = ems_realloc(h, 8);
        check(err == 0, "ems_realloc", err);
        err = ems_handle_pages(h, &pages);
        check(err == 0 && pages == 8, "ems_handle_pages after realloc", err);
    }
    err = ems_free(h);
    check(err == 0, "ems_free", err);
    err = ems_map(h, 0, 0);
    check(err == EMS_E_HANDLE, "ems_map with a free handle", err);
}

int
main(void)
{
    test_xms();
    test_ems();
    if (failures == 0)
        puts("PASS memext");
    return failures != 0;
}
