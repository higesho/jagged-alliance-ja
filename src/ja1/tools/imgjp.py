# 絵の中の英語の見出しを日本語の目印（DOSBox の拡大後に東雲 12 で描き直される）に替える。
#   text/images.json: { "MAIN.DAT": { "MAPPAN.PCC": [ 操作, ... ] } }
#   操作:
#     {"erase": [x0, y0, x1, y1], "ink": [色...]}   枠の中の字の色の点を、同じ行の近くの地の色で埋める（ink 省略時は枠の外にない色）
#     {"fill": [x0, y0, x1, y1, 色]}
#     {"copy": [sx, sy, w, h, dx, dy]}               絵の中の別の所を写す
#     {"t": "給料", "x": 10, "y": 20, "c": 14, "sh": 8, "adv": 6}   目印を描く（sh 省略可）
#     {"big": "新しいゲーム", "x":, "y":, "size":, "c":, "sh": [色...], "font": "BIZUDPGothic-Bold.ttf"}  大きな字を直に描く
#   python tools/imgjp.py で work/imgjp/ に見本（目印のまま／拡大して描き直した姿）を書き出す
import os, sys, io, json, struct, zlib
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE); GAME = os.path.dirname(ROOT)
sys.path.insert(0, HERE)
import numpy as np
from PIL import Image, ImageDraw, ImageFont
import jadat

FW = {chr(0x21 + i): chr(0xff01 + i) for i in range(94)}
FW[' '] = '　'
FW['-'] = chr(0x2212)

def spec():
    return json.load(open(os.path.join(ROOT, 'text', 'images.json'), encoding='utf-8'))

def pcx(data):
    im = Image.open(io.BytesIO(data)); im.load()
    return np.array(im), im.getpalette()

_codes = {}
def code(i):
    import make_patch as M
    if 'all' not in _codes or len(_codes['all']) < (i + 1) * 6:
        _codes['all'] = M.marker_codes(max(i + 1, 3000))
    c = _codes['all']
    return c[i * 6:i * 6 + 6]

def norm(t):
    return ''.join(FW.get(ch, ch) for ch in t)

DORD = list(range(2, 24, 2)) + list(range(1, 24, 2))
def erase(a, x0, y0, x1, y1, ink=None):
    r = a[y0:y1, x0:x1]
    if ink is None:
        ring = np.concatenate([a[max(0, y0 - 3):y0, x0:x1].ravel(), a[y1:y1 + 3, x0:x1].ravel(),
                               a[y0:y1, max(0, x0 - 3):x0].ravel(), a[y0:y1, x1:x1 + 3].ravel()])
        cin = set(np.unique(r).tolist()); cring = {}
        for v in ring.tolist(): cring[v] = cring.get(v, 0) + 1
        ink = [c for c in cin if cring.get(c, 0) <= 1]
    m = np.isin(r, ink)
    src = r.copy()
    h, w = r.shape
    for y in range(h):
        for x in range(w):
            if not m[y, x]: continue
            col = None
            for d in DORD:          # 偶数の距離を先に（網目の地の模様を崩さない）
                if x - d >= 0 and not m[y, x - d]: col = src[y, x - d]; break
                if x + d < w and not m[y, x + d]: col = src[y, x + d]; break
            if col is None:
                for d in range(1, 12):
                    if y - d >= 0 and not m[y - d, x]: col = src[y - d, x]; break
                    if y + d < h and not m[y + d, x]: col = src[y + d, x]; break
            if col is not None: r[y, x] = col
    return ink

def marker(a, x, y, gi, c, sh):
    cd = code(gi)
    H, W = a.shape
    for r in range(6):
        for cc in range(6):            # 影は 6 列目まで（7 列目は見つける所で使わないので描かない）
            if x + cc >= W or y + r >= H: continue
            on = cc < 6 and (cd[r] >> cc) & 1
            lon = cc > 0 and (cd[r] >> (cc - 1)) & 1
            if on: a[y + r, x + cc] = c
            elif lon and sh is not None: a[y + r, x + cc] = sh
    # 枠の中で目印でない所に同じ色があれば、隣の色に替える（見つけられなくなるので）
    for r in range(6):
        for cc in range(6):
            if (cd[r] >> cc) & 1 or a[y + r, x + cc] != c: continue
            for v in (a[y + r, x + cc - 1] if cc else None, a[y + r - 1, x + cc] if r else None, sh, 0):
                if v is not None and v != c: a[y + r, x + cc] = v; break

def big(a, op, pal):
    """大きな字を直に描く。box の中ほどに、rot 度（左回り）回して置く。edge は縁の色、sh は右下の影（遠い順）"""
    f = ImageFont.truetype(os.path.join(ROOT, 'font', op.get('font', 'BIZUDPGothic-Bold.ttf')), op['size'])
    H, W = a.shape
    x0, y0, x1, y1 = op.get('box', [op.get('x', 0), op.get('y', 0), W, H])
    tw = int(f.getlength(op['big'])) + 8; th = op['size'] * 2
    m = Image.new('L', (tw, th), 0)
    ImageDraw.Draw(m).text((4, th // 2), op['big'], font=f, fill=255, anchor='lm')
    if op.get('rot'): m = m.rotate(op['rot'], resample=Image.BICUBIC, expand=True)
    m = np.array(m) >= op.get('thr', 110)
    ys, xs = np.nonzero(m)
    m = m[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
    h, w = m.shape
    if 'box' in op: ox = x0 + (x1 - x0 - w) // 2; oy = y0 + (y1 - y0 - h) // 2
    else: ox, oy = x0, y0
    full = np.zeros((H, W), bool)
    hh = min(h, H - oy); ww = min(w, W - ox)
    full[oy:oy + hh, ox:ox + ww] = m[:hh, :ww]
    sh = op.get('sh', [])
    for k in range(len(sh), 0, -1):
        t = np.zeros_like(full); t[k:, k:] = full[:-k, :-k]
        a[t] = sh[k - 1]
    if 'edge' in op:
        e = np.zeros_like(full)
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                e |= np.roll(np.roll(full, dy, 0), dx, 1)
        a[e & ~full] = op['edge']
    a[full] = op['c']

def apply(a, ops, enc, pal=None, other=None):
    boxes = []
    for op in ops:
        if 'bgfrom' in op:          # 同じ書庫の別の絵から写す [名前, sx, sy, w, h, dx, dy]
            n, sx, sy, w, h, dx, dy = op['bgfrom']; b = other(n)
            a[dy:dy + h, dx:dx + w] = b[sy:sy + h, sx:sx + w]; boxes.append((dx, dy, dx + w, dy + h))
        elif 'erase' in op:
            x0, y0, x1, y1 = op['erase']; erase(a, x0, y0, x1, y1, op.get('ink')); boxes.append((x0, y0, x1, y1))
        elif 'fill' in op:
            x0, y0, x1, y1, c = op['fill']; a[y0:y1, x0:x1] = c; boxes.append((x0, y0, x1, y1))
        elif 'copy' in op:
            sx, sy, w, h, dx, dy = op['copy']; a[dy:dy + h, dx:dx + w] = a[sy:sy + h, sx:sx + w].copy(); boxes.append((dx, dy, dx + w, dy + h))
        elif 'lab' in op:
            x0, y0, x1, y1 = op['lab']
            if not op.get('keep'): erase(a, x0, y0, x1, y1, op.get('ink')); boxes.append((x0, y0, x1, y1))
            t = norm(op['t']); w = 6 * len(t); al = op.get('al', 'l')
            x = x0 if al == 'l' else x1 - w if al == 'r' else x0 + (x1 - x0 - w) // 2
            x += op.get('dx', 0)
            y = op.get('y', y0 + (y1 - y0 - 6) // 2)
            for ch in t:
                if ch != '　':
                    enc.code(ch); marker(a, x, y, enc.idx[ch], op['c'], op.get('sh'))
                    boxes.append((x, y, x + 7, y + 6))
                x += 6
            op['x'], op['y'] = x - 6 * len(t), y       # 見本で使う
        elif 't' in op:
            x, y, adv = op['x'], op['y'], op.get('adv', 6)
            vert = op.get('v')
            for ch in norm(op['t']):
                if ch != '　':
                    enc.code(ch); marker(a, x, y, enc.idx[ch], op['c'], op.get('sh'))
                    boxes.append((x, y, x + 7, y + 6))
                if vert: y += op.get('vadv', 7)
                else: x += adv
        elif 'big' in op:
            big(a, op, pal); boxes.append(tuple(op.get('box', [0, 0, a.shape[1], a.shape[0]])))
    return boxes

def zero_pack(b):
    out = bytearray(); i = 0; n = len(b)
    while i < n:
        if b[i] == 0:
            j = i
            while j < n and j - i < 255 and b[j] == 0: j += 1
            out += bytes([0, j - i]); i = j
        else:
            out.append(b[i]); i += 1
    return bytes(out)

def merge_boxes(bs, W, H):
    bs = [(max(0, x0), max(0, y0), min(W, x1), min(H, y1)) for x0, y0, x1, y1 in bs]
    bs = [b for b in bs if b[2] > b[0] and b[3] > b[1]]
    changed = True
    while changed:
        changed = False; out = []
        for b in bs:
            for i, o in enumerate(out):
                if b[0] <= o[2] and o[0] <= b[2] and b[1] <= o[3] and o[1] <= b[3]:
                    out[i] = (min(b[0], o[0]), min(b[1], o[1]), max(b[2], o[2]), max(b[3], o[3])); changed = True; break
            else: out.append(b)
        bs = out
    return bs

def sections(enc):
    """('I', 書庫ごと), ('C', 色) と、見本用の (書庫, 名前, 元, 新, 色の表, 目印の一覧)"""
    sp = spec(); out = []; cols = set(); prev = []
    for dat, ents in sp.items():
        if dat.startswith('_'): continue
        path = os.path.join(GAME, 'DAT', dat)
        d, mx, cnt, table = jadat.read(path)
        body = b''; n = 0
        for name, ops in ents.items():
            if name.startswith('_'): continue
            e = [t for t in table if t[0].upper() == name.upper()]
            if not e: raise KeyError('%s に %s がない' % (dat, name))
            _, off, size, _ = e[0]
            a0, pal = pcx(d[off:off + size]); a = a0.copy()
            def other(n):
                q = [t for t in table if t[0].upper() == n.upper()][0]
                return pcx(d[q[1]:q[1] + q[2]])[0]
            boxes = apply(a, ops, enc, pal, other)
            for op in ops:
                if 't' in op:
                    cols.add(op['c'])
                    if 'lab' in op and not op.get('keep'): pass
            H, W = a.shape
            rects = b''; nr = 0
            for x0, y0, x1, y1 in merge_boxes(boxes, W, H):
                x = (a[y0:y1, x0:x1] ^ a0[y0:y1, x0:x1]).astype(np.uint8).tobytes()
                if not any(x): continue
                z = zero_pack(x)
                rects += struct.pack('<4HI', x0, y0, x1 - x0, y1 - y0, len(z)) + z + b'\0' * ((-len(z)) % 4); nr += 1
            body += name.encode('latin-1').ljust(16, b'\0') + struct.pack('<I', nr) + rects; n += 1
            prev.append((dat, name, a0, a, pal, ops))
        sec = dat.encode('latin-1').ljust(16, b'\0') + struct.pack('<III', len(d), zlib.crc32(d) & 0xffffffff, n) + body
        out.append((b'I', sec))
    cl = sorted(cols)
    out.append((b'C', struct.pack('<I', len(cl)) + bytes(cl)))
    return out, prev

def preview(prev, enc, shino):
    """見本: 左に目印のままの 2 倍、右に拡大後の姿（目印を消して東雲 12 を描く）"""
    od = os.path.join(ROOT, 'work', 'imgjp'); os.makedirs(od, exist_ok=True)
    for dat, name, a0, a, pal, ops in prev:
        P = np.array(pal[:768], dtype=np.uint8).reshape(256, 3)
        H, W = a.shape
        k = 2
        clean = np.zeros_like(a, dtype=bool); marks = []
        for op in ops:
            if 't' not in op: continue
            x, y = op['x'], op['y']
            if 'lab' in op: op = dict(op, v=None)
            for ch in norm(op['t']):
                if ch != '　':
                    gi = enc.idx[ch]; cd = code(gi)
                    for r in range(6):
                        for cc in range(7):
                            if y + r >= H or x + cc >= W: continue
                            on = cc < 6 and (cd[r] >> cc) & 1; lon = cc > 0 and (cd[r] >> (cc - 1)) & 1
                            if (on and a[y + r, x + cc] == op['c']) or (cc < 6 and not on and lon and op.get('sh') is not None and a[y + r, x + cc] == op['sh']):
                                clean[y + r, x + cc] = True
                    marks.append((x, y, ch, op['c'], op.get('sh')))
                if op.get('v'): y += op.get('vadv', 7)
                else: x += op.get('adv', 6)
        b = a.copy()
        for y in range(H):
            for x in range(W):
                if not clean[y, x]: continue
                for d in range(1, 13):
                    if x - d >= 0 and not clean[y, x - d]: b[y, x] = a[y, x - d]; break
                    if x + d < W and not clean[y, x + d]: b[y, x] = a[y, x + d]; break
        img = P[b].repeat(k, 0).repeat(k, 1)
        for x, y, ch, c, sh in marks:
            s = shino[ch]
            for dx, dy, col in ([(1, 0, sh), (0, 1, sh), (1, 1, sh)] if sh is not None else []) + [(0, 0, c)]:
                for R in range(12):
                    v = s[R]
                    for C in range(12):
                        if v >> (15 - C) & 1:
                            yy, xx = y * k + R + dy, x * k + C + dx
                            if yy < H * k and xx < W * k: img[yy, xx] = P[col]
        L = P[a].repeat(k, 0).repeat(k, 1)
        Image.fromarray(np.concatenate([L, img], 1)).save(os.path.join(od, '%s_%s.png' % (dat.split('.')[0], name.split('.')[0])))

if __name__ == '__main__':
    import make_patch as M
    secs, prev = sections(M.ENC)
    sh = {}
    for ch in M.ENC.chars:
        b = M.shino_bytes(ch); sh[ch] = [struct.unpack('>H', b[i * 2:i * 2 + 2])[0] for i in range(12)]
    preview(prev, M.ENC, sh)
    print('images', len(prev), 'sections', [(t, len(s)) for t, s in secs])
