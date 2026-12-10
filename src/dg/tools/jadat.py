# Jagged Alliance の DAT 書庫: 名前[16] u32 max u32 count; 項目 32 バイト（名前[16] u32 off u32 size ...）
#   python tools/jadat.py list FILE | extract FILE OUTDIR
import sys, os, struct
def read(path):
    d = open(path, 'rb').read()
    mx, cnt = struct.unpack_from('<II', d, 0x10)
    ents = []
    for i in range(cnt):
        o = 0x20 + i * 32
        name = d[o:o + 16].split(b'\0')[0].decode('latin1')
        off, size = struct.unpack_from('<II', d, o + 16)
        ents.append((name, off, size, d[o + 24:o + 32]))
    return d, mx, cnt, ents
def data_of(d, off, size, mx):
    # 位置は表の後ろ（0x20 + max*32）から数えるかを試す
    return d[off:off + size]
if __name__ == '__main__':
    d, mx, cnt, ents = read(sys.argv[2])
    if sys.argv[1] == 'list':
        print('max', mx, 'count', cnt, 'size', len(d))
        for e in ents: print('%-16s %8x %8x %s %r' % (e[0], e[1], e[2], e[3].hex(), d[e[1]:e[1] + 8]))
    elif sys.argv[1] == 'extract':
        out = sys.argv[3]; os.makedirs(out, exist_ok=True)
        for i, e in enumerate(ents):
            open(os.path.join(out, '%03d_%s' % (i, e[0] or 'noname')), 'wb').write(d[e[1]:e[1] + e[2]])
