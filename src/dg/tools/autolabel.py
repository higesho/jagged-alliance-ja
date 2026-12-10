# 絵の中の英語の見出しを自動で探して番号付きの見本を作る
#   python tools/autolabel.py DAT NAME [GAPWORD]  → work/autolab/DAT_NAME.png と .json
#   字の色: 小さな連結成分（字の形）を多く作る色を字の色とみなす。字を横に並べて語・句にまとめる
import sys, os, io, json, collections
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE); sys.path.insert(0, HERE)
import numpy as np, jadat
from PIL import Image, ImageDraw

def comps(m):
    H, W = m.shape; seen = np.zeros_like(m); out = []
    ys, xs = np.nonzero(m)
    for y, x in zip(ys.tolist(), xs.tolist()):
        if seen[y, x]: continue
        st = [(y, x)]; seen[y, x] = 1; y0 = y1 = y; x0 = x1 = x; n = 0
        while st:
            cy, cx = st.pop(); n += 1
            y0 = min(y0, cy); y1 = max(y1, cy); x0 = min(x0, cx); x1 = max(x1, cx)
            for dy in (-1, 0, 1):
                for dx in (-1, 0, 1):
                    ny, nx = cy + dy, cx + dx
                    if 0 <= ny < H and 0 <= nx < W and m[ny, nx] and not seen[ny, nx]: seen[ny, nx] = 1; st.append((ny, nx))
        out.append((x0, y0, x1 + 1, y1 + 1, n))
    return out

def load(dat, name):
    d, mx, cnt, ents = jadat.read(os.path.join(ROOT, '..', 'DAT', dat))
    e = [x for x in ents if x[0].upper() == name.upper()][0]
    im = Image.open(io.BytesIO(d[e[1]:e[1] + e[2]])); im.load()
    pal = im.getpalette()
    if name.upper().endswith('.PCC'):
        for x in ents:
            if x[0].upper().endswith('.PCX'):
                p = Image.open(io.BytesIO(d[x[1]:x[1] + x[2]])); p.load(); pal = p.getpalette(); break
    return np.array(im), pal

def find(a, hmin=4, hmax=9):
    H, W = a.shape
    score = {}
    for c in np.unique(a).tolist():
        m = a == c
        if m.sum() > H * W * 0.25: continue
        cs = comps(m)
        let = [k for k in cs if hmin <= k[3] - k[1] <= hmax and 1 <= k[2] - k[0] <= 9]
        if len(let) >= 3 and len(let) >= 0.4 * len(cs): score[c] = len(let)
    return score

def group(a, cols, gap):
    m = np.isin(a, cols)
    cs = [list(k[:4]) for k in comps(m) if 2 <= k[3] - k[1] <= 10 and k[2] - k[0] <= 12]
    changed = True
    while changed:
        changed = False
        cs.sort(key=lambda k: (k[0], k[1]))
        out = []
        for k in cs:
            for b in out:
                ov = min(b[3], k[3]) - max(b[1], k[1])
                if ov >= 0.5 * min(b[3] - b[1], k[3] - k[1]) and k[0] - b[2] <= gap and b[0] - k[2] <= gap:
                    b[0] = min(b[0], k[0]); b[1] = min(b[1], k[1]); b[2] = max(b[2], k[2]); b[3] = max(b[3], k[3]); changed = True; break
            else:
                out.append(k)
        cs = out
    return sorted([b for b in cs if b[2] - b[0] >= 6 and b[3] - b[1] >= 4], key=lambda b: (b[1], b[0]))

def main():
    dat, name = sys.argv[1], sys.argv[2]; gap = int(sys.argv[3]) if len(sys.argv) > 3 else 8
    a, pal = load(dat, name)
    sc = find(a)
    cols = sorted(sc, key=lambda c: -sc[c])
    boxes = group(a, cols, gap)
    os.makedirs(os.path.join(ROOT, 'work', 'autolab'), exist_ok=True)
    im = Image.fromarray(a, 'P'); im.putpalette(pal); im = im.convert('RGB')
    S = 3
    im = im.resize((a.shape[1] * S, a.shape[0] * S), Image.NEAREST)
    dr = ImageDraw.Draw(im)
    for i, b in enumerate(boxes):
        dr.rectangle([b[0] * S - 1, b[1] * S - 1, b[2] * S, b[3] * S], outline=(255, 0, 255))
        dr.text((b[0] * S, b[1] * S - 10), str(i), fill=(0, 255, 255))
    base = os.path.join(ROOT, 'work', 'autolab', '%s_%s' % (dat.split('.')[0], name.split('.')[0]))
    im.save(base + '.png')
    inkc = collections.Counter()
    for b in boxes:
        r = a[b[1]:b[3], b[0]:b[2]]
        for c in cols: inkc[c] += int((r == c).sum())
    json.dump(dict(cols=cols, boxes=boxes), open(base + '.json', 'w'))
    print(name, 'cols', ['%02x:%d' % (c, sc[c]) for c in cols], len(boxes), 'boxes')
    for i, b in enumerate(boxes): print(i, b)

if __name__ == '__main__':
    main()
