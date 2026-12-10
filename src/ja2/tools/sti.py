import struct
def read_sti(path_or_bytes):
    d = path_or_bytes if isinstance(path_or_bytes,(bytes,bytearray)) else open(path_or_bytes,'rb').read()
    sig = d[:4]
    usize, csize, transp, flags, h, w = struct.unpack_from('<IIIIHH', d, 4)
    # header 64 bytes: STCI, initsize, storedsize, transpvalue, flags, height, width, then union(20), depth etc
    hdr = {}
    if flags & 0x0008:  # indexed
        nc, nsub, rd, gd, bd = struct.unpack_from('<IHBBB', d, 24)
    depth = d[60]
    appsize = struct.unpack_from('<I', d, 61-1+4)[0] if False else None
    off = 64
    pal = None
    if flags & 0x0008:
        pal = d[off:off+256*3]; off += 768
        subs = []
        for i in range(nsub):
            so, ss, ox, oy, hh, ww = struct.unpack_from('<IIhhHH', d, off); off += 16
            subs.append(dict(off=so, size=ss, ox=ox, oy=oy, h=hh, w=ww))
        data = d[off:]
        return dict(flags=flags, pal=pal, subs=subs, data=data, depth=depth, appdata_off=off+sum(1 for _ in [])) 
    return dict(flags=flags, h=h, w=w, depth=depth, data=d[64:])
def etrle_decode(buf, w, h):
    out = bytearray(w*h); i=0; x=0; y=0; p=0
    while y < h and i < len(buf):
        b = buf[i]; i+=1
        if b == 0:
            y += 1; x = 0; continue
        if b & 0x80:
            n = b & 0x7f; x += n
        else:
            n = b; out[y*w+x:y*w+x+n] = buf[i:i+n]; i += n; x += n
    return out
