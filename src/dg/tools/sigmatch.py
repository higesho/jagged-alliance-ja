# 第1作の JA.EXE の関数の場所を、DG.EXE の中でバイト列の一致で探す
#   python tools/sigmatch.py 0x358d0 0x35880 ...（第1作の VA）
# fixup の掛かる 4 バイトは比べない
import sys, os, re
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from le import LE
A = LE(os.path.join(HERE, '..', '..', '..', 'Jagged Alliance', 'JA.EXE'))
B = LE(os.path.join(HERE, '..', '..', 'DG.EXE'))

def masks(L):
    m = [bytearray(len(x)) for x in L.mem]
    for oi, off, st, fl, tobj, toff, pi in L.fix:
        n = 2 if (st & 0xf) == 2 else (6 if (st & 0xf) == 6 else 4)
        for k in range(n):
            if 0 <= off + k < len(m[oi]): m[oi][off + k] = 1
    return m
MA = masks(A); MB = masks(B)

def find(va, n=40):
    oi = A.obj_of(va); off = va - A.objs[oi]['base']
    pat = A.mem[oi][off:off + n]; msk = MA[oi][off:off + n]
    rx = b''.join(b'.' if msk[k] else re.escape(bytes([pat[k]])) for k in range(n))
    hits = [m.start() for m in re.finditer(rx, bytes(B.mem[0]), re.S)]
    return [hex(B.objs[0]['base'] + h) for h in hits]

if __name__ == '__main__':
    for a in sys.argv[1:]:
        va = int(a, 16)
        for n in (48, 32, 24, 16, 12):
            h = find(va, n)
            if h: print(a, n, h[:8]); break
        else: print(a, 'なし')
