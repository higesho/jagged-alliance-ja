import pefile, struct
class Img:
    def __init__(s, path):
        s.pe = pefile.PE(path)
        s.base = s.pe.OPTIONAL_HEADER.ImageBase
        s.img = bytearray(s.pe.get_memory_mapped_image())
        s.secs = [(x.Name.rstrip(b'\0').decode(), s.base+x.VirtualAddress, x.Misc_VirtualSize, x.SizeOfRawData) for x in s.pe.sections]
    def rd(s, va, n): return bytes(s.img[va-s.base:va-s.base+n])
    def u32(s, va): return struct.unpack_from('<I', s.img, va-s.base)[0]
    def wstr(s, va, maxn=4000):
        o = va - s.base; out=[]
        while len(out) < maxn and o+1 < len(s.img):
            c = s.img[o] | (s.img[o+1]<<8)
            if c == 0: break
            out.append(chr(c)); o += 2
        return ''.join(out)
    def astr(s, va, maxn=4000):
        o = va - s.base; e = s.img.find(b'\0', o)
        return s.img[o:e].decode('latin1')
    def sec(s, name):
        for x in s.secs:
            if x[0]==name: return x
