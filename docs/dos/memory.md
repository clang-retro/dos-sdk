# XMS and EMS memory

A DOS program can use memory above 640 KiB through two services:

- **XMS** (eXtended Memory Specification) gives blocks of memory above
  1 MiB. An XMS driver supplies it: HIMEM.SYS, HIMEMX, JemmEx or QEMM.
- **EMS** (Expanded Memory Specification) gives 16 KiB pages that the
  program maps into a page frame below 1 MiB. An expanded memory manager
  supplies it: EMM386, JemmEx, QEMM or the driver of an EMS board.

The C library has a client for each service: `<xms.h>` and `<ems.h>`.
The SDK does not supply the driver. Load the driver in `CONFIG.SYS` on the
DOS system. DOSBox has a driver for each service.

The functions are the same in all 16-bit memory models and in 32-bit
programs (`i386-pc-msdos`).

## Return values

Each function that does an operation gives `0` when it is successful.
Else it gives an error code:

- `XMS_E_NODRIVER` or `EMS_E_NODRIVER` (`0x01`) when no driver is
  installed.
- The error code of the driver (`0x80` to `0xFF`). The header names each
  code. `xms_strerror` and `ems_strerror` give a short English text.

You do not have to call `xms_init` or `ems_init`. The other functions call
them. Call them to find out if a driver is installed.

## XMS

| Function | XMS function | Operation |
| --- | --- | --- |
| `xms_init` | INT 2Fh 4300h, 4310h | Finds the driver. |
| `xms_version`, `xms_driver_revision`, `xms_hma_exists` | 00h | Give the version data. |
| `xms_query_free` | 08h, 88h | Gives the largest free block and the total free memory, in KiB. |
| `xms_alloc` | 09h, 89h | Allocates a block. Gives its handle. |
| `xms_free` | 0Ah | Frees a block. |
| `xms_realloc` | 0Fh, 8Fh | Changes the size of a block. |
| `xms_lock` | 0Ch | Locks a block. Gives its 32-bit physical address. |
| `xms_unlock` | 0Dh | Unlocks a block. |
| `xms_handle_info` | 0Eh, 8Eh | Gives the lock count, the free handles and the size. |
| `xms_move` | 0Bh | Moves memory, as a `struct xms_move` tells. |
| `xms_copy_to`, `xms_copy_from` | 0Bh | Copy data between a buffer and a block. |
| `xms_a20_enable`, `xms_a20_disable`, `xms_a20_query` | 05h, 06h, 07h | Control the A20 line. |
| `xms_hma_request`, `xms_hma_release` | 01h, 02h | Allocate and free the HMA. |
| `xms_umb_alloc`, `xms_umb_free` | 10h, 11h | Allocate and free upper memory blocks. |

Example:

```c
#include <stdio.h>
#include <xms.h>

int main(void)
{
    static char buf[4096];
    xms_handle_t h;
    unsigned long phys;
    int err = xms_alloc(1024, &h);         /* 1 MiB */
    if (err) {
        printf("XMS: %s\n", xms_strerror(err));
        return 1;
    }
    xms_copy_to(h, 0, buf, sizeof buf);    /* buffer to block */
    xms_copy_from(buf, h, 0, sizeof buf);  /* block to buffer */
    if (xms_lock(h, &phys) == 0) {
        printf("physical address %08lX\n", phys);
        xms_unlock(h);
    }
    xms_free(h);
    return 0;
}
```

Notes:

- The copy functions accept odd lengths and odd offsets. `xms_move`
  accepts only even lengths, as the specification tells.
- A 16-bit program uses the 16-bit XMS functions. Thus a block has at most
  65535 KiB. A 32-bit program uses the XMS 3.0 functions when the driver
  has them.
- Free each block before the program stops. DOS does not free XMS blocks.

### Physical addresses and devices

A locked block does not move. `xms_lock` gives the 32-bit physical address
of its first byte. The block is contiguous in physical memory. Give this
address to a device that reads memory with DMA or bus mastering, for
example the graphics translation table (GTT) of a graphics card.

A 32-bit program can also read and write the block as memory. Map the
physical address with `__dpmi_physical_address_mapping`:

```c
#include <dpmi.h>
#include <xms.h>

/* Allocates kb KiB of XMS memory, locks it and maps it. Gives a pointer
 * to the memory and puts the physical address in *phys, or gives a null
 * pointer. */
void *alloc_physical(unsigned long kb, xms_handle_t *h, unsigned long *phys)
{
    if (xms_alloc(kb, h))
        return 0;
    if (xms_lock(*h, phys)) {
        xms_free(*h);
        return 0;
    }
    __dpmi_meminfo mi = { 0, kb * 1024, *phys };
    if (__dpmi_physical_address_mapping(&mi)) {
        xms_unlock(*h);
        xms_free(*h);
        return 0;
    }
    return (void *)mi.address;
}
```

## EMS

| Function | EMS function | Operation |
| --- | --- | --- |
| `ems_init` | 40h, 41h, 46h | Finds the manager (the `EMMXXXX0` device). |
| `ems_version` | 46h | Gives the version as BCD (`0x40` is 4.0). |
| `ems_frame_segment` | 41h | Gives the segment of the page frame. |
| `ems_frame` | 41h | Gives a pointer to a physical page (0 to 3) of the page frame. |
| `ems_query_free` | 42h | Gives the free pages and all pages. |
| `ems_alloc` | 43h | Allocates pages. Gives the handle. |
| `ems_map` | 44h | Maps a logical page into a physical page. |
| `ems_free` | 45h | Frees a handle and its pages. |
| `ems_save_map`, `ems_restore_map` | 47h, 48h | Save and restore the page map. |
| `ems_handle_pages` | 4Ch | Gives the number of pages of a handle. |
| `ems_realloc` | 51h | Changes the number of pages (EMS 4.0). |

`ems_frame` gives an `ems_ptr_t`. In a 16-bit program this is a far
pointer (`void __far *`). In a 32-bit program it is a flat pointer.

Example (16-bit):

```c
#include <ems.h>

int main(void)
{
    ems_handle_t h;
    if (ems_alloc(4, &h))                  /* 64 KiB */
        return 1;
    ems_map(h, 0, 2);                      /* logical page 2 to physical page 0 */
    unsigned char __far *p = ems_frame(0);
    p[0] = 42;
    ems_free(h);
    return 0;
}
```

Free each handle before the program stops. DOS does not free EMS pages.

## 32-bit programs and DOS/32A

A 32-bit program starts with the DOS/32A extender. At startup, DOS/32A
takes all free extended memory for the heap of the program. Then
`xms_alloc` and `ems_alloc` fail with "no free memory". To keep memory
free for XMS and EMS, set a limit for DOS/32A. Use one of these
procedures:

- Set the limit in the program file with `dos32a-extmem.py` (in
  `share/clang-retro` of the toolchain package). The value is in KiB:

  ```sh
  clang --config=dos32.cfg -O2 app.c -o app.exe
  python3 dos32a-extmem.py app.exe 8192
  ```

  `dos32a-extmem.py app.exe` shows the limit. `all` removes the limit.

- Set the environment variable `DOS32A` before you start the program:

  ```
  SET DOS32A=/EXTMEM:8192
  ```

The limit is for the heap of DOS/32A. The program gets the remaining
memory with `<xms.h>` or `<ems.h>`.

## Tests

`tests/dos/memext.c` tests the two clients. It runs in DOSBox, which has
an XMS driver and an EMS manager. The smoke test of the toolchain package
runs it in the tiny, small, large and huge models and as a 32-bit program.
