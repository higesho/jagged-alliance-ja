# 絵の中の英字を日本語にした絵を作り、元の絵との差（XOR を詰めたもの）を build/imgp.bin に書く。
#   python tools/imgpatch.py        … 差を作り、work/img/ に見比べ用の PNG を書く
# 原作の絵そのものは配らない。差だけを DLL に入れ、読み込んだ直後に当てる。
import os, sys, json, struct, csv
import numpy as np
from PIL import Image, ImageDraw, ImageFont
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
from sti import etrle_decode
import make_patch as MP

TTF = os.path.join(ROOT, 'font', 'BIZUDPGothic-Bold.ttf')
OUTDIR = os.path.join(ROOT, 'work', 'img')

# ------------------------------------------------------------------ STI
def load_sti(path):
    d = open(path, 'rb').read()
    usize, csize, transp, flags, h, w = struct.unpack_from('<IIIIHH', d, 4)
    assert flags & 8 and flags & 0x20, 'ETRLE の 8 ビットの絵だけ扱う'
    nc, nsub = struct.unpack_from('<IH', d, 24)
    off = 64; pal = np.frombuffer(d[off:off + 768], np.uint8).reshape(256, 3).astype(int); off += 768
    subs = []
    for i in range(nsub):
        so, ss, ox, oy, hh, ww = struct.unpack_from('<IIhhHH', d, off); off += 16
        subs.append((so, ss, hh, ww))
    data = d[off:]
    out = []
    for so, ss, hh, ww in subs:
        raw = data[so:so + ss]
        px = np.frombuffer(bytes(etrle_decode(raw, ww, hh)), np.uint8).reshape(hh, ww).copy() if ww and hh else None
        out.append((px, lit0(raw)))
    return pal, out

def lit0(raw):  # 透明でない 0 番の画素があるか（あると作り直しで透明になってしまう）
    i = 0; n0 = 0
    while i < len(raw):
        b = raw[i]; i += 1
        if b == 0 or b & 0x80: continue
        n0 += raw[i:i + b].count(0); i += b
    return n0

def find_sti(dirname, name):
    for d in ([dirname] if dirname else ['Interface', 'Laptop', 'Loadscreens']):
        p = os.path.join(ROOT, 'orig', d, name + '.STI')
        if os.path.exists(p): return d, p
    return None, None

# ------------------------------------------------------------------ 色
def lum(c): return 0.299 * c[..., 0] + 0.587 * c[..., 1] + 0.114 * c[..., 2]
class Pal:
    def __init__(self, pal): self.p = pal; self.cache = {}
    def near(self, rgb):
        k = tuple(int(v) for v in rgb)
        if k not in self.cache:
            d = ((self.p[1:] - np.array(k)) ** 2).sum(1)
            self.cache[k] = int(d.argmin()) + 1
        return self.cache[k]

# ------------------------------------------------------------------ 字の形
def bitmap_text(text, font):
    """font: k12 / k8 / m8。1 文字ずつ並べた 0/1 の配列（行は \n で分ける）"""
    lines = text.split('\n'); rows = []
    for ln in lines:
        cols = []
        for ch in ln:
            if font == 'm8':
                g = MP.render(MP.fonts()['m'], ord(ch), 8, 8, 1)
                cw = 4 if ord(ch) < 128 else 8; h = 8
            elif font == 'k8':
                if 'k8' not in MP._f: MP._f['k8'] = MP.bdf(os.path.join(ROOT, 'font', 'k8x12.bdf'))
                g = MP.render(MP._f['k8'], ord(ch), 8, 12, 2)
                cw = 4 if ord(ch) < 128 else 8; h = 12
            else:
                g = MP.render(MP.fonts()['k'], ord(ch), 6, 12, 2) if ord(ch) < 128 else MP.render(MP.fonts()['k'], MP.jis(ch), 12, 12, 2)
                cw = 6 if ord(ch) < 128 else 12; h = 12
            a = np.zeros((h, cw), np.uint8)
            if g is not None:
                for y in range(h):
                    for x in range(min(cw, len(g[y]))): a[y, x] = g[y][x]
            cols.append(a)
        rows.append(np.concatenate(cols, 1) if cols else np.zeros((12, 1), np.uint8))
    W = max(r.shape[1] for r in rows)
    return np.concatenate([np.pad(r, ((0, 0), (0, W - r.shape[1]))) for r in rows], 0)

def tt_text(text, size):
    f = ImageFont.truetype(TTF, size)
    lines = text.split('\n')
    W = max(int(f.getlength(l)) for l in lines) + 4; LH = size + 1; H = LH * len(lines) + 4
    im = Image.new('L', (W, H), 0); dr = ImageDraw.Draw(im)
    for i, l in enumerate(lines): dr.text((2, 2 + i * LH), l, font=f, fill=255)
    a = (np.array(im) >= 110).astype(np.uint8)
    ys, xs = np.nonzero(a)
    return a[ys.min():ys.max() + 1, xs.min():xs.max() + 1]

def bold(a):
    b = a.copy(); b[:, 1:] |= a[:, :-1]
    return np.pad(b, ((0, 0), (0, 1)))[:, :a.shape[1] + 1] if False else b

def shape_for(text, w, h, font=None):
    """幅 w・高さ h に収まるいちばん大きい字の形を選ぶ"""
    cands = []
    if font: cands = [font]
    else:
        if h >= 15: cands += ['tt%d' % s for s in range(min(h + 4, 30), 13, -1)]
        cands += ['k12b', 'k12', 'k8', 'm8']
    best = None
    for c in cands:
        if c.startswith('tt'):
            a = tt_text(text, int(c[2:]))
            if int(c[2:]) >= 18: a = np.pad(a, ((0, 0), (0, 1))); a[:, 1:] |= a[:, :-1].copy()
        elif c == 'k12b': a = bold(bitmap_text(text, 'k12'))
        else: a = bitmap_text(text, c)
        best = a
        if a.shape[1] <= w and a.shape[0] <= h + 2: return a, c
    return best, cands[-1]

# ------------------------------------------------------------------ 描き替え
def inpaint(rgb, mask, iters=60):
    """mask の所を周りの色からならす"""
    out = rgb.astype(float).copy()
    known = ~mask
    ys, xs = np.nonzero(mask)
    if len(ys) == 0: return out
    for c in range(3):
        v = out[..., c]; v[mask] = v[known].mean() if known.any() else 0
    for _ in range(iters):
        p = np.pad(out, ((1, 1), (1, 1), (0, 0)), mode='edge')
        avg = (p[:-2, 1:-1] + p[2:, 1:-1] + p[1:-1, :-2] + p[1:-1, 2:]) / 4
        out[mask] = avg[mask]
    return out

def edit(px, pal, P, rects, text, opt):
    """px: 番号の絵（0=透明）。rects: この字の範囲。戻り値: 新しい番号の絵"""
    h, w = px.shape
    rgb = pal[px]; opaque = px != 0
    x0, y0, x1, y1 = rects
    g = opt.get('grow', 1)
    x0 = max(0, x0 - g); y0 = max(0, y0 - g); x1 = min(w, x1 + 1 + g); y1 = min(h, y1 + 1 + g)
    new = px.copy()
    if opt.get('full'):
        # 絵全体が字: 行ごとの明るい色（字の地色）を拾い、黒縁で新しく描く
        rowc = []
        thr = max(12, 0.45 * np.percentile(lum(rgb[opaque]), 99))
        for y in range(h):
            r = rgb[y][opaque[y] & (lum(rgb[y]) > thr)]
            rowc.append(np.median(r, 0) if len(r) else None)
        good = [c for c in rowc if c is not None]
        rowc = [c if c is not None else good[len(good) // 2] for c in rowc]
        a, fc = shape_for(text, w - 4, h - 2, opt.get('font'))
        ah, aw = a.shape
        ox = (w - aw) // 2; oy = (h - ah) // 2
        canvas = np.zeros((h, w), np.uint8); canvas[oy:oy + ah, ox:ox + aw] = a[:h - oy, :w - ox]
        edge = np.zeros_like(canvas)
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1): edge |= np.roll(np.roll(canvas, dy, 0), dx, 1)
        black = P.near((8, 8, 0))
        new[:] = 0
        new[edge.astype(bool)] = black
        # 行の位置を字の高さに引き伸ばして色を当てる
        for y in range(h):
            yy = int((y - oy) * (len(good) - 1) / max(1, ah - 1)) if ah > 1 else 0
            yy = min(max(yy, 0), h - 1)
            c = P.near(rowc[min(yy + 1, h - 1)])
            new[y][canvas[y].astype(bool)] = c
        return new, fc
    sub = rgb[y0:y1, x0:x1]; subop = opaque[y0:y1, x0:x1]
    # 地の色（枠のすぐ外）
    ring = []
    for y in range(max(0, y0 - 1), min(h, y1 + 1)):
        for x in (x0 - 1, x1):
            if 0 <= x < w and opaque[y, x]: ring.append(rgb[y, x])
    for x in range(max(0, x0 - 1), min(w, x1 + 1)):
        for y in (y0 - 1, y1):
            if 0 <= y < h and opaque[y, x]: ring.append(rgb[y, x])
    bg = np.median(np.array(ring), 0) if ring else np.median(sub[subop], 0)
    d = np.sqrt(((sub - bg) ** 2).sum(-1))
    cand = sub[subop & (d > 50)]
    if len(cand) == 0: cand = sub[subop]
    L = lum(cand); lighter = L.mean() > lum(bg)
    if opt.get('tone') == 'light': lighter = True
    elif opt.get('tone') == 'dark': lighter = False
    order = np.argsort(L)
    k = max(1, len(order) * 3 // 10)
    tc = cand[order[-k:]].mean(0) if lighter else cand[order[:k]].mean(0)
    shadow = lighter and (lum(sub[subop]) < 45).mean() > 0.04 and lum(bg) > 55
    if 'shadow' in opt: shadow = bool(opt['shadow'])
    if 'color' in opt: tc = np.array(opt['color'])
    # 消す
    if opt.get('copy'):
        dx, dy = opt['copy']
        for y in range(y0, y1):
            for x in range(x0, x1):
                sx, sy = x + dx, y + dy
                if 0 <= sx < w and 0 <= sy < h and px[sy, sx]: new[y, x] = px[sy, sx]
    elif opt.get('vcopy'):
        yb = y1 if y1 < h else y0 - 1
        for y in range(y0, y1):
            for x in range(x0, x1):
                if px[yb, x]: new[y, x] = px[yb, x]
    else:
        m = np.zeros((h, w), bool); m[y0:y1, x0:x1] = True; m &= opaque
        if opt.get('maskfill'): m &= (rgb[..., 0] - rgb[..., 2]) > opt['maskfill'][0]
        fill = inpaint(rgb, m)
        if 'bgcol' in opt: fill[m] = np.array(opt['bgcol'], float)
        rng = np.random.default_rng(1)
        # 地の模様のばらつきを少し残す
        noise = rng.normal(0, np.std(np.array(ring), 0).mean() * opt.get('noise', 0.35) if ring else 0, (h, w, 3))
        for y, x in zip(*np.nonzero(m)): new[y, x] = P.near(np.clip(fill[y, x] + noise[y, x], 0, 255))
    # 描く
    bw, bh = x1 - x0, y1 - y0
    roomw = min(w - 2, max(bw, w - 4)) if opt.get('wide', 1) else bw
    a, fc = shape_for(text, roomw, bh, opt.get('font'))
    ah, aw = a.shape
    cx = (x0 + x1) // 2; cy = (y0 + y1) // 2
    if opt.get('center'): cx, cy = opt['center']
    ox = cx - aw // 2; oy = cy - ah // 2
    ox = min(max(ox, 1), w - aw - 1) if aw < w - 2 else max(0, (w - aw) // 2)
    oy = min(max(oy, 0), h - ah) if ah <= h else 0
    ti = P.near(tc); si = P.near((5, 5, 5))
    keep = None
    if opt.get('_ref') is not None and opt['_ref'].shape == px.shape:
        keep = (opt['_orig'] != opt['_ref']) & opaque
        keep[:y0] = keep[y1:] = False; keep[:, :x0] = keep[:, x1:] = False
        new[keep] = opt['_orig'][keep]
    if opt.get('occl'):
        dd = np.sqrt(((rgb - bg) ** 2).sum(-1)); dt = np.sqrt(((rgb - tc) ** 2).sum(-1))
        keep = (dd > 70) & (dt > 70) & (lum(rgb) > 45) & opaque
        keep[:y0] = keep[y1:] = False; keep[:, :x0] = keep[:, x1:] = False
        new[keep] = px[keep]
    for yy in range(ah):
        for xx in range(aw):
            if not a[yy, xx]: continue
            y, x = oy + yy, ox + xx
            if shadow and 0 <= y + 1 < h and 0 <= x + 1 < w and not (yy + 1 < ah and xx + 1 < aw and a[yy + 1, xx + 1]):
                if keep is None or not keep[y + 1, x + 1]: new[y + 1, x + 1] = si
    if opt.get('outline'):
        oi = P.near((10, 8, 4))
        for yy in range(-1, ah + 1):
            for xx in range(-1, aw + 1):
                y, x = oy + yy, ox + xx
                if not (0 <= y < h and 0 <= x < opt.get('clipx', w)): continue
                if 0 <= yy < ah and 0 <= xx < aw and a[yy, xx]: continue
                if any(0 <= yy + dy < ah and 0 <= xx + dx < aw and a[yy + dy, xx + dx] for dy in (-1, 0, 1) for dx in (-1, 0, 1)):
                    new[y, x] = oi
    for yy in range(ah):
        for xx in range(aw):
            y, x = oy + yy, ox + xx
            if a[yy, xx] and 0 <= y < h and 0 <= x < opt.get('clipx', w) and (keep is None or not keep[y, x]): new[y, x] = ti
    return new, fc

# ------------------------------------------------------------------ 差を詰める
def varint(n):
    b = bytearray()
    while True:
        if n < 0x80: b.append(n); return bytes(b)
        b.append((n & 0x7f) | 0x80); n >>= 7
def pack_diff(a, b):
    x = (a ^ b).ravel(); n = len(x); i = 0; out = bytearray()
    while i < n:
        j = i
        while j < n and x[j] == 0: j += 1
        if j >= n: break
        k = j
        while k < n and (x[k] != 0 or (k + 1 < n and x[k + 1] != 0) or (k + 2 < n and x[k + 2] != 0)): k += 1
        out += varint(j - i) + varint(k - j) + bytes(x[j:k]); i = k
    return bytes(out)

def main():
    spec = json.load(open(os.path.join(ROOT, 'text', 'images.json'), encoding='utf-8'))['items']
    rows = list(csv.DictReader(open(os.path.join(ROOT, 'work', 'sti', 'english_images.tsv'), encoding='utf-8'), delimiter='\t'))
    os.makedirs(OUTDIR, exist_ok=True)
    by_file = {}
    for it in spec:
        by_file.setdefault((it.get('dir'), it['file']), []).append(it)
    entries = []; blob = bytearray(); report = []
    for (dirname, name), items in by_file.items():
        d, path = find_sti(dirname, name)
        if not path: print('絵がない', name); continue
        pal, subs = load_sti(path); P = Pal(pal)
        cur = {i: s[0].copy() for i, s in enumerate(subs) if s[0] is not None}
        touched = set()
        for it in items:
            rs = [r for r in rows if r['file'] == name and r['dir'] == d and r['text'].split(' (')[0] == it['en']]
            if not rs: rs = [r for r in rows if r['file'] == name and r['text'].split(' (')[0] == it['en']]
            if 'rect' in it:
                x0, y0, x1, y1 = it['rect']
                rs = [dict(sub=str(k), x0=x0, y0=y0, x1=x1, y1=y1) for k in it.get('subs', [0])]
            if not rs: print('一覧にない', name, it['en']); continue
            for r in rs:
                s = int(r['sub'])
                if s not in cur: continue
                rect = [int(r['x0']), int(r['y0']), int(r['x1']), int(r['y1'])]
                op = dict(it)
                if 'ref' in it and subs[it['ref']][0] is not None:
                    op['_ref'] = subs[it['ref']][0]; op['_orig'] = subs[s][0]
                cur[s], fc = edit(cur[s], pal, P, rect, it['jp'], op)
                touched.add(s); report.append('%s:%d %s -> %s (%s)' % (name, s, it['en'], it['jp'], fc))
        for s in sorted(touched):
            o = subs[s][0]; n = cur[s]
            if subs[s][1]: print('注意: 透明でない 0 番の画素', name, s, subs[s][1])
            dd = pack_diff(o, n)
            h = MP.fnv1a((name + '.STI').upper().encode())
            entries.append((h, s, o.shape[1], o.shape[0], len(blob), len(dd))); blob += dd
            a = Image.fromarray(o, 'P'); a.putpalette(pal.astype(np.uint8).ravel().tolist())
            b = Image.fromarray(n, 'P'); b.putpalette(pal.astype(np.uint8).ravel().tolist())
            c = Image.new('RGB', (o.shape[1], o.shape[0] * 2 + 2), (255, 0, 255))
            c.paste(a.convert('RGB'), (0, 0)); c.paste(b.convert('RGB'), (0, o.shape[0] + 2))
            c = c.resize((c.width * 2, c.height * 2), Image.NEAREST)
            c.save(os.path.join(OUTDIR, '%s_%02d.png' % (name, s)))
    out = struct.pack('<I', len(entries))
    for e in entries: out += struct.pack('<IHHHHII', e[0], e[1], e[2], e[3], 0, e[4], e[5])
    out += bytes(blob)
    open(os.path.join(ROOT, 'build', 'imgp.bin'), 'wb').write(out)
    open(os.path.join(OUTDIR, 'report.txt'), 'w', encoding='utf-8').write('\n'.join(report))
    print('絵', len(entries), '差', len(blob), 'バイト')

if __name__ == '__main__':
    main()
