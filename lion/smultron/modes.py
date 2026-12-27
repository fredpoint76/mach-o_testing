#!/usr/bin/python3
# modes.py ARCHIVE: give back their execute permission to the programs and libraries
# of Mac OS X in a cpio archive "newc", also when it is several archives in a row.
# Some tools lose it when they extract the packages, and launchd then cannot start
# the programs. Only the mode of files that begin like a Mach-O file changes.
import mmap, sys

THIN = (b'\xce\xfa\xed\xfe', b'\xcf\xfa\xed\xfe')

def macho(head):
    # a universal file starts like a Java class, whose next number is 45 or more
    return head[:4] in THIN or (head[:4] == b'\xca\xfe\xba\xbe' and
                                0 < int.from_bytes(head[4:8], 'big') < 20)

with open(sys.argv[1], 'r+b') as f, mmap.mmap(f.fileno(), 0) as m:
    pos = changed = 0
    while pos + 110 <= len(m):
        if m[pos] == 0:                 # padding between two archives
            pos += 4
            continue
        if m[pos:pos + 6] not in (b'070701', b'070702'):
            sys.exit('modes.py: not a header at %d' % pos)
        mode, size, name = (int(m[pos + 6 + 8 * i:pos + 14 + 8 * i], 16) for i in (1, 6, 11))
        data = (pos + 110 + name + 3) & ~3
        if mode & 0o170000 == 0o100000 and mode & 0o111 != 0o111 and macho(m[data:data + 8]):
            m[pos + 14:pos + 22] = b'%08X' % (mode | 0o111)
            changed += 1
        pos = (data + size + 3) & ~3
print('%d files are executable again' % changed)
