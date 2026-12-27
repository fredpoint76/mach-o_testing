#!/usr/bin/python3
# site.py DIRECTORY: make the picture and the file to download of the test site
import random, struct, sys, zlib

w, h = 240, 120
rows = b''.join(b'\0' + bytes(v for x in range(w) for v in (x * 255 // w, y * 255 // h, 160)) for y in range(h))
part = lambda kind, data: struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
with open(sys.argv[1] + '/image.png', 'wb') as f:
    f.write(b'\x89PNG\r\n\x1a\n' + part(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) +
            part(b'IDAT', zlib.compress(rows)) + part(b'IEND', b''))
with open(sys.argv[1] + '/fichier.bin', 'wb') as f:
    f.write(random.Random(7).randbytes(1500000))
