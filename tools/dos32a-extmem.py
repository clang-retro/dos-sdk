#!/usr/bin/env python3
"""Set the extended memory limit of a 32-bit DOS program.

    dos32a-extmem.py PROGRAM.EXE [KIB | all]

A 32-bit DOS program (i386-pc-msdos) starts with the DOS/32A extender.
At startup, DOS/32A takes all free extended memory (XMS or VCPI) by
default. Then the program cannot allocate XMS blocks with <xms.h> or EMS
pages with <ems.h>. Give a limit in KiB to keep the remaining memory free.
"all" removes the limit. With no limit argument, the tool prints the
current limit.

The limit is in the "ID32" configuration block of DOS/32A, in the stub at
the start of the program. The environment variable DOS32A=/EXTMEM:KIB
sets the same limit when the program runs.
"""
import struct
import sys

# The offset of the limit (in bytes) after the "ID32" signature.
LIMIT_OFFSET = 16
ALL = 0xFFFFFFFF


def find_config(data):
    """Give the offset of the DOS/32A configuration block, or exit."""
    if data[:2] != b'MZ':
        sys.exit('dos32a-extmem: not an MZ file')
    i = data.find(b'ID32', 0, 4096)
    if i < 0:
        sys.exit('dos32a-extmem: no DOS/32A configuration block')
    return i


def describe(limit):
    """Give the text for a limit value."""
    return 'all' if limit == ALL else '%d KiB' % (limit // 1024)


def main(argv):
    """Read or set the limit, as the command line tells."""
    if len(argv) not in (2, 3):
        sys.exit(__doc__.strip().split('\n\n')[1].strip())
    path = argv[1]
    data = bytearray(open(path, 'rb').read())
    i = find_config(data) + LIMIT_OFFSET
    (old,) = struct.unpack_from('<I', data, i)
    if len(argv) == 2:
        print(describe(old))
        return
    if argv[2] == 'all':
        new = ALL
    else:
        kib = int(argv[2], 0)
        if not 0 < kib < ALL // 1024:
            sys.exit('dos32a-extmem: the limit is not valid')
        new = kib * 1024
    struct.pack_into('<I', data, i, new)
    open(path, 'wb').write(data)
    print('%s: %s -> %s' % (path, describe(old), describe(new)))


if __name__ == '__main__':
    main(sys.argv)
