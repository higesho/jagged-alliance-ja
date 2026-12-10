# 試験版の重ね描きの確かめ: DLL に元の画面（320x200）と見つけた字を書き出させ、
#  - 画面に残っている目印（全部の色で探す）が、見つけた字の一覧に全部入っているか
#  - 一覧に無い目印の残り（一部だけの目印）がないか
# を調べる。capture/NAME_lo.png（元の画面、見つけた字に枠）も書く
#   python tools/hicheck.py NAME
import sys, os, time, struct
from PIL import Image, ImageDraw
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
D = os.path.join(os.environ['LOCALAPPDATA'], 'JADG_JP')

def codes():
    b = open(os.path.join(ROOT, 'build', 'patch.bin'), 'rb').read()
    n_s = struct.unpack_from('<I', b, 8)[0]; p = 12
    for _ in range(n_s):
        t, ln = struct.unpack_from('<II', b, p); d = b[p + 8:p + 8 + ln]; p += 8 + ln
        if t == ord('F'):
            n = struct.unpack_from('<I', d)[0]
            off = 4 + n * (8 + 24 + 1 + 24)
            return [d[off + g * 6: off + g * 6 + 6] for g in range(n)]

def dump():
    req = os.path.join(D, 'dump.req'); out = os.path.join(D, 'dump.bin')
    if os.path.exists(out): os.remove(out)
    open(req, 'w').close()
    for _ in range(100):
        time.sleep(0.1)
        if os.path.exists(out) and not os.path.exists(req): break
    time.sleep(0.2)
    b = open(out, 'rb').read()
    W, H, n, mx0, my0, mx1, my1, ncol = struct.unpack_from('<8i', b); p = 32
    src = b[p:p + W * H]; p += W * H
    pal = b[p:p + 1024]; p += 1024
    pls = [struct.unpack_from('<6i', b, p + 24 * i) for i in range(n)]; p += 24 * n
    cols = list(struct.unpack_from('<%di' % ncol, b, p))
    return W, H, src, pal, pls, (mx0, my0, mx1, my1), cols

def main(name):
    cd = codes()
    keys = {}
    for g, c in enumerate(cd):
        k = 0
        for r in range(6): k |= (c[r] & 63) << (6 * r)
        keys[k] = g
    W, H, src, pal, pls, mr, cols = dump()
    px = lambda x, y: src[y * W + x]
    found = set((x, y) for x, y, g, c, sh, held in pls)
    # 全部の色で目印を探す
    import numpy as np
    A = np.frombuffer(src, np.uint8).reshape(H, W)
    kl = np.array(sorted(keys), np.int64)
    miss = []
    for cc in np.unique(A):
        B = (A == cc).astype(np.int64)
        K = np.zeros((H - 5, W - 5), np.int64)
        for r in range(6):
            for i in range(6): K |= B[r:H - 5 + r, i:W - 5 + i] << (6 * r + i)
        ys, xs = np.nonzero(np.isin(K, kl))
        for y, x in zip(ys, xs):
            if (int(x), int(y)) not in found: miss.append((int(x), int(y), keys[int(K[y, x])], int(cc)))
    im = Image.frombytes('P', (W, H), src)
    im.putpalette(bytes(v for i in range(256) for v in pal[i * 4:i * 4 + 3]))
    im = im.convert('RGB').resize((W * 3, H * 3), Image.NEAREST)
    dr = ImageDraw.Draw(im)
    for x, y, g, c, sh, held in pls: dr.rectangle((x * 3, y * 3, x * 3 + 18, y * 3 + 18), outline=(0, 255, 0) if not held else (255, 255, 0))
    for x, y, g, c in miss: dr.rectangle((x * 3, y * 3, x * 3 + 18, y * 3 + 18), outline=(255, 0, 255))
    dr.rectangle(tuple(v * 3 for v in mr), outline=(0, 128, 255))
    out = os.path.join(ROOT, 'capture', name + '_lo.png'); im.save(out)
    print('glyphs %d (held %d), colors %s, mouse %s, missed markers %d' % (len(pls), sum(p[5] for p in pls), cols, mr, len(miss)))
    for m in miss[:20]: print('  missed', m)
    for p in pls:
        if p[4] < 0: print('  no shadow', p)
    print(out)

if __name__ == '__main__':
    main(sys.argv[1])
