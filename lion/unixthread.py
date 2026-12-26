"""Replace LC_MAIN with LC_UNIXTHREAD: dyld of 10.7 does not know LC_MAIN."""
import struct,sys
d=bytearray(open(sys.argv[1],'rb').read())
n,sz=struct.unpack_from('<II',d,16); o=32; cmds=[]; text=None; first=1<<62
for _ in range(n):
    c,s=struct.unpack_from('<II',d,o); b=bytes(d[o:o+s]); o+=s
    if c==0x19:
        if b[8:24].rstrip(b'\0')==b'__TEXT': text=struct.unpack_from('<Q',b,24)[0]
        for i in range(struct.unpack_from('<I',b,64)[0]):
            off=struct.unpack_from('<I',b,72+80*i+48)[0]
            if off: first=min(first,off)
    cmds.append((c,b))
out=b''
for c,b in cmds:
    if c==0x80000028:
        r=[0]*21; r[16]=text+struct.unpack_from('<Q',b,8)[0]
        b=struct.pack('<IIII21Q',5,184,4,42,*r)
    out+=b
assert 32+len(out)<=first
d[32:32+len(out)]=out; struct.pack_into('<I',d,20,len(out))
open(sys.argv[2],'wb').write(d)
