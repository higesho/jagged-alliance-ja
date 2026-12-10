import struct, sys, os
def read_slf(path):
    d = open(path,'rb').read()
    name = d[:256].split(b'\0')[0]; p2 = d[256:512].split(b'\0')[0]
    n, used = struct.unpack_from('<ii', d, 512)
    ents = []
    base = len(d) - n*280
    for i in range(n):
        o = base + i*280
        fn = d[o:o+256].split(b'\0')[0].decode('latin1')
        off, ln, st = struct.unpack_from('<IIB', d, o+256)
        if st == 0:
            ents.append((fn, off, ln))
    return name, p2, ents, d
if __name__ == '__main__':
    name, p2, ents, d = read_slf(sys.argv[1])
    print(name, p2, len(ents))
    if len(sys.argv) > 2:
        out = sys.argv[2]
        for fn, off, ln in ents:
            fp = os.path.join(out, fn.replace(chr(92),'/'))
            os.makedirs(os.path.dirname(fp) or out, exist_ok=True)
            open(fp,'wb').write(d[off:off+ln])
    else:
        for e in ents[:400]: print(e)
