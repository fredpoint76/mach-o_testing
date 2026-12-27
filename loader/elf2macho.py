#!/usr/bin/env python3
"""Convert a static ELF executable to a static Mach-O one, or build a FAT file.

    elf2macho.py INPUT.elf OUTPUT
    elf2macho.py --dyld PATH INPUT.elf OUTPUT   (program that asks for dyld)
    elf2macho.py --dylinker INPUT.elf OUTPUT    (dyld itself)
    elf2macho.py --fat OUTPUT MACHO...

With --arm64e first, the program is one for arm64e. An ELF section with the name
__all_image_info is one in the Mach-O file too: the kernel looks for it in dyld.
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


def find_section(elf, wanted):
    """Address and size of a section, or None. Only for 64 bits."""
    shoff = struct.unpack_from("<Q", elf, 40)[0]
    shsize, shnum, names = struct.unpack_from("<HHH", elf, 58)
    sections = [struct.unpack_from("<IIQQQQ", elf, shoff + i * shsize)
                for i in range(shnum)]
    for name, _, _, va, _, size in sections:
        name += sections[names][4]
        if elf[name:elf.index(b"\0", name)] == wanted:
            return va, size
    return None


def convert(elf, filetype=2, dyld=None, arm64e=False):
    if elf[:4] != b"\x7fELF":
        sys.exit("not an ELF file")
    is64 = elf[4] == 2
    machine = struct.unpack_from("<H", elf, 18)[0]
    cpu, sub, flavor, words, pc_word, cpu64 = CPUS[machine]
    if arm64e:
        sub = 0x80000002    # with a version of the ABI, which is 0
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

    info = find_section(elf, b"__all_image_info") if is64 else None

    def segment(name, va, size, off, filesz, prot):
        fmt = "<II16sQQQQIIII" if is64 else "<II16sIIIIIIII"
        sect = b""
        if info and va <= info[0] < va + size:
            name = "__DATA"
            sect = struct.pack("<16s16sQQ8I", b"__all_image_info", b"__DATA",
                               *info, off + info[0] - va, *[0] * 7)
        return struct.pack(fmt, 0x19 if is64 else 1,
                           struct.calcsize(fmt) + len(sect),
                           name.encode(), va, size, off, filesz, prot, prot,
                           1 if sect else 0, 0) + sect

    cmds = []
    if filetype == 2:
        low = min(va for va, *_ in loads)
        if dyld:
            low -= PAGE     # dyld reads the header: map it before the rest
        # At most 4 GB, as on Darwin: the stack may be below the program
        cmds.append(segment("__PAGEZERO", 0, min(low, 1 << 32), 0, 0, 0))
        if dyld:
            cmds.append(segment("__HEADER", low, PAGE, 0, PAGE, 1))
            path = dyld.encode() + b"\0"
            path = path.ljust((len(path) + 7) & -8, b"\0")
            cmds.append(struct.pack("<III", 0xe, 12 + len(path), 12) + path)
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
    head = struct.pack("<7I", 0xfeedfacf if is64 else 0xfeedface, cpu, sub, filetype,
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
    arm64e = args[:1] == ["--arm64e"]
    args = args[arm64e:]
    if len(args) >= 3 and args[0] == "--fat":
        out = args[1]
        result = fat([open(f, "rb").read() for f in args[2:]])
    elif len(args) == 4 and args[0] == "--dyld":
        out = args[3]
        result = convert(open(args[2], "rb").read(), dyld=args[1],
                         arm64e=arm64e)
    elif len(args) == 3 and args[0] == "--dylinker":
        out = args[2]
        result = convert(open(args[1], "rb").read(), filetype=7,
                         arm64e=arm64e)
    elif len(args) == 2:
        out = args[1]
        result = convert(open(args[0], "rb").read())
    else:
        sys.exit(__doc__)
    with open(out, "wb") as f:
        f.write(result)


if __name__ == "__main__":
    main(sys.argv[1:])
