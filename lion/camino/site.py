#!/usr/bin/python3
# site.py DIRECTORY: make the picture, the sound and the file to download of the test site
import math, os, random, struct, sys, zlib

w, h = 240, 120
rows = b''.join(b'\0' + bytes(v for x in range(w) for v in (x * 255 // w, y * 255 // h, 160)) for y in range(h))
part = lambda kind, data: struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
with open(sys.argv[1] + '/image.png', 'wb') as f:
    f.write(b'\x89PNG\r\n\x1a\n' + part(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) +
            part(b'IDAT', zlib.compress(rows)) + part(b'IEND', b''))
# Three notes, 16 bits, 44100 Hz, 2 channels
rate, notes = 44100, (440, 554.37, 659.26)
sound = b''.join(struct.pack('<hh', v, v) for n in notes for i in range(rate // 2)
                 for v in [int(9000 * math.sin(2 * math.pi * n * i / rate) * min(1, i / 500, (rate / 2 - i) / 5000))])
with open(sys.argv[1] + '/son.wav', 'wb') as f:
    f.write(b'RIFF' + struct.pack('<I', 36 + len(sound)) + b'WAVEfmt ' + struct.pack('<IHHIIHH', 16, 1, 2, rate, rate * 4, 4, 16) +
            b'data' + struct.pack('<I', len(sound)) + sound)
# busybox httpd gives a .wav as text/html, which Camino does not play: use a program
with open(sys.argv[1] + '/cgi-bin/son.wav', 'w') as f:
    f.write('#!/bin/busybox sh\nprintf "Content-Type: audio/wav\\r\\nContent-Length: %d\\r\\n\\r\\n"\ncat /www/son.wav\n' %
            (44 + len(sound)))
os.chmod(sys.argv[1] + '/cgi-bin/son.wav', 0o755)
with open(sys.argv[1] + '/fichier.bin', 'wb') as f:
    f.write(random.Random(7).randbytes(1500000))
