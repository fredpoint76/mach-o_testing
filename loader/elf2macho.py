#!/usr/bin/env python3
"""Convert a static ELF executable to a static Mach-O one, or build a FAT file.

    elf2macho.py INPUT.elf OUTPUT
    elf2macho.py --fat OUTPUT MACHO...

Only what the loader needs is written: __PAGEZERO, one segment for each PT_LOAD
and LC_UNIXTHREAD. This makes test programs without a Mac.
"""
import struct
import sys

PAGE = 0x4000   # Darwin/arm64 uses 16K pages, which is also fine for x86

# ELF machine: (cpu type, cpu subtype, flavor, state words, pc word, 64 bits)
CPUS = {
    3:   (0x00000007, 3, 1, 16, 10, False),
    62:  (0x01000007, 3, 4, 42, 32, True),
    183: (0x0100000c, 0, 6, 68, 64, True),
}


def align(n):
    return (n + PAGE - 1) & -PAGE


def convert(elf):
    if elf[:4] != b"\x7fELF":
        sys.exit("not an ELF file")
    is64 = elf[4] == 2
    machine = struct.unpack_from("<H", elf, 18)[0]
    cpu, sub, flavor, words, pc_word, cpu64 = CPUS[machine]
    if is64 != cpu64:
        sys.exit("unsupported ELF class for this machine")
    if is64:
        entry, phoff = struct.unpack_from("<QQ", elf, 24)
        phsize, phnum = struct.unpack_from("<HH", elf, 54)
    else:
        entry, phoff = struct.unpack_from("<II", elf, 24)
        phsize, phnum = struct.unpack_from("<HH", elf, 42)

    loads = []
    for i in range(phnum):
        ph = phoff + i * phsize
        if is64:
            kind, flags, off, va, _, filesz, memsz = \
                struct.unpack_from("<IIQQQQQ", elf, ph)
        else:
            kind, off, va, _, filesz, memsz, flags = \
                struct.unpack_from("<IIIIIII", elf, ph)
        if kind != 1:
            continue
        # Extend the segment downwards to a page boundary
        pad = va % PAGE
        body = b"\0" * pad + elf[off:off + filesz]
        # ELF has X=1 W=2 R=4, Mach-O has R=1 W=2 X=4
        prot = (flags >> 2 & 1) | (flags & 2) | (flags & 1) << 2
        loads.append((va - pad, memsz + pad, body, prot))

    def segment(name, va, size, off, filesz, prot):
        fmt = "<II16sQQQQIIII" if is64 else "<II16sIIIIIIII"
        return struct.pack(fmt, 0x19 if is64 else 1, struct.calcsize(fmt),
                           name.encode(), va, size, off, filesz, prot, prot,
                           0, 0)

    cmds = [segment("__PAGEZERO", 0, min(va for va, *_ in loads), 0, 0, 0)]
    pos, data = PAGE, b""
    for i, (va, memsz, body, prot) in enumerate(loads):
        cmds.append(segment("__SEG%d" % i, va, memsz, pos if body else 0,
                            len(body), prot))
        body = body.ljust(align(len(body)), b"\xaa")    # must not be visible
        data += body
        pos += len(body)

    state = [0] * words
    state[pc_word] = entry & 0xffffffff
    if is64:
        state[pc_word + 1] = entry >> 32
    cmds.append(struct.pack("<IIII%dI" % words, 5, 16 + 4 * words, flavor,
                            words, *state))

    blob = b"".join(cmds)
    head = struct.pack("<7I", 0xfeedfacf if is64 else 0xfeedface, cpu, sub, 2,
                       len(cmds), len(blob), 1)
    if is64:
        head += struct.pack("<I", 0)
    return (head + blob).ljust(PAGE, b"\0") + data


def fat(files):
    pos, archs, data = PAGE, b"", b""
    for f in files:
        cpu, sub = struct.unpack_from("<II", f, 4)
        archs += struct.pack(">5I", cpu, sub, pos, len(f), 14)
        f = f.ljust(align(len(f)), b"\0")
        data += f
        pos += len(f)
    head = struct.pack(">II", 0xcafebabe, len(files)) + archs
    return head.ljust(PAGE, b"\0") + data


def main(args):
    if len(args) >= 3 and args[0] == "--fat":
        out = args[1]
        result = fat([open(f, "rb").read() for f in args[2:]])
    elif len(args) == 2:
        out = args[1]
        result = convert(open(args[0], "rb").read())
    else:
        sys.exit(__doc__)
    with open(out, "wb") as f:
        f.write(result)


if __name__ == "__main__":
    main(sys.argv[1:])
