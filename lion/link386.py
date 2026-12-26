#!/usr/bin/env python3
"""Build a dynamic i386 Mach-O program without a Mac.

    link386.py SOURCE.c OUTPUT LIBS.tbd...

lld does not link for i386 Darwin. So clang builds the program as ELF, whose
calls work the same way for the types used here, with a table of pointers to
the imported symbols. This table and the program are then written as Mach-O,
and dyld fills the table. An imported function is reached by a jump through its
pointer; for imported data, the source has to use the pointer, __p_NAME.
"""
import re, struct, subprocess, sys, tempfile, os

PAGE = 0x1000
BASE = 0x20000


def up(n):
    return (n + PAGE - 1) & -PAGE


def uleb(n):
    out = b""
    while True:
        b = n & 0x7f
        n >>= 7
        out += bytes([b | (0x80 if n else 0)])
        if not n:
            return out


def main(src, out, tbds):
    libs, owner = [], {}
    for i, f in enumerate(tbds):
        t = open(f).read()
        get = lambda k: re.search(k + r":\s*'?([^'\n]+)", t).group(1)
        libs.append((get("install-name"), get("current-version"), get("compatibility-version")))
        for s in re.search(r"symbols:\s*\[(.*?)\]", t, re.S).group(1).split(","):
            if s.strip() != "dyld_stub_binder":
                owner[s.strip()[1:]] = i + 1        # without the first _

    with tempfile.TemporaryDirectory() as d:
        o, s, elf = (os.path.join(d, n) for n in ("a.o", "imp.s", "a.elf"))
        cc = ["clang", "--target=i386-linux-gnu", "-msse2"]
        subprocess.check_call(cc + ["-O1", "-ffreestanding", "-fno-pic", "-fno-stack-protector", "-fno-builtin",
                                    "-fno-asynchronous-unwind-tables", "-nostdinc", "-c", src, "-o", o])
        undef = subprocess.check_output(["nm", "-u", o], text=True).split()
        names = sorted({n[4:] if n.startswith("__p_") else n for n in undef if n != "U"})
        for n in names:
            if n not in owner:
                sys.exit("no library has " + n)
        with open(s, "w") as f:
            f.write('.section .note.GNU-stack,"",@progbits\n')
            for n in names:
                f.write(f".data\n.globl __p_{n}\n__p_{n}: .long 0\n.text\n.globl {n}\n{n}: jmp *__p_{n}\n")
        subprocess.check_call(cc + ["-c", s, "-o", s + ".o"])
        subprocess.check_call(["ld.lld", "-m", "elf_i386", "-static", "-e", "start", "--image-base=%d" % BASE,
                               "-z", "norelro", "-z", "separate-code", "-z", "max-page-size=%d" % PAGE,
                               "--build-id=none", o, s + ".o", "-o", elf])
        syms = dict((n, int(a, 16)) for a, _, n in
                    (l.split() for l in subprocess.check_output(["nm", elf], text=True).splitlines()))
        e = open(elf, "rb").read()

    entry, phoff = struct.unpack_from("<II", e, 24)
    phsize, phnum = struct.unpack_from("<HH", e, 42)
    segs = [("__PAGEZERO", 0, PAGE, b"", 0), ("__TEXT", BASE - PAGE, PAGE, None, 5)]
    for i in range(phnum):
        kind, off, va, _, filesz, memsz, flags, _ = struct.unpack_from("<8I", e, phoff + i * phsize)
        if kind == 1:
            pad = va % PAGE
            prot = (flags >> 2 & 1) | (flags & 2) | (flags & 1) << 2
            segs.append(("__DATA" if flags & 2 else "__SEG%d" % i, va - pad, up(memsz + pad),
                         b"\0" * pad + e[off:off + filesz], prot))

    bind = b"\x51"                                   # type: pointer
    for n in names:
        va = syms["__p_" + n]
        k = next(i for i, g in enumerate(segs) if g[4] & 2 and g[1] <= va < g[1] + g[2])
        bind += bytes([0x10 | owner[n], 0x40]) + b"_" + n.encode() + b"\0" + bytes([0x70 | k]) \
            + uleb(va - segs[k][1]) + b"\x90"
    bind = (bind + b"\0").ljust((len(bind) + 8) & -8, b"\0")

    # An undefined symbol for each import, for tools and for dyld's messages
    strs, nlist = b"\0", b""
    for n in names:
        nlist += struct.pack("<IBBHI", len(strs), 1, 0, owner[n] << 8, 0)
        strs += b"_" + n.encode() + b"\0"

    pos, data, cmds = PAGE, b"", []

    def seg(name, va, size, off, filesz, prot, body=False):
        # llvm-objdump wants a section where dyld has something to bind
        sects = []
        if body:
            sects.append(("__data" if prot & 2 else "__text" if prot & 4 else "__const", va, filesz, off, 0))
            if up(filesz) < size or (prot & 2 and filesz < size):
                sects.append(("__bss", va + filesz, size - filesz, 0, 1))
        return struct.pack("<II16s8I", 1, 56 + 68 * len(sects), name.encode(), va, size, off, filesz,
                           7 if prot else 0, prot, len(sects), 0) + b"".join(
            struct.pack("<16s16s9I", n.encode(), name.encode(), a, z, o, 0, 0, 0, f, 0, 0) for n, a, z, o, f in sects)
    for name, va, size, body, prot in segs:
        if body is None:
            cmds.append(seg(name, va, size, 0, PAGE, prot))
            continue
        cmds.append(seg(name, va, size, pos if body else 0, len(body), prot, True))
        data += body.ljust(up(len(body)), b"\0")
        pos += up(len(body))
    link = bind + nlist + strs
    end = max(g[1] + g[2] for g in segs)
    cmds.append(seg("__LINKEDIT", end, up(len(link)), pos, len(link), 1))
    cmds.append(struct.pack("<12I", 0x80000022, 48, 0, 0, pos, len(bind), 0, 0, 0, 0, 0, 0))
    cmds.append(struct.pack("<6I", 2, 24, pos + len(bind), len(names), pos + len(bind) + len(nlist), len(strs)))
    cmds.append(struct.pack("<20I", 0xb, 80, 0, 0, 0, 0, 0, len(names), *[0] * 12))

    def path(cmd, p, head=()):
        p = p.encode() + b"\0"
        off = 12 + 4 * len(head)
        p = p.ljust((len(p) + off + 3 & -4) - off, b"\0")
        return struct.pack("<III%dI" % len(head), cmd, off + len(p), off, *head) + p

    def ver(v):
        a = [int(x) for x in v.split(".")] + [0, 0]
        return a[0] << 16 | a[1] << 8 | a[2]
    cmds.append(path(0xe, "/usr/lib/dyld"))
    state = [0] * 16
    state[10] = entry
    cmds.append(struct.pack("<4I16I", 5, 80, 1, 16, *state))
    for name, cur, compat in libs:
        cmds.append(path(0xc, name, (2, ver(cur), ver(compat))))
    blob = b"".join(cmds)
    head = struct.pack("<7I", 0xfeedface, 7, 3, 2, len(cmds), len(blob), 0x85)
    assert len(head + blob) <= PAGE
    with open(out, "wb") as f:
        f.write((head + blob).ljust(PAGE, b"\0") + data + link)
    os.chmod(out, 0o755)


if __name__ == "__main__":
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2], sys.argv[3:])
