# 絵の中の見出しの位置を探す: python tools/labels.py DAT NAME 色,色
import sys, os
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import numpy as np, jadat, imgjp
d, mx, cnt, t = jadat.read(os.path.join(imgjp.GAME, 'DAT', sys.argv[1]))
e = [x for x in t if x[0].upper() == sys.argv[2].upper()][0]
a, pal = imgjp.pcx(d[e[1]:e[1] + e[2]])
cols = [int(c, 0) for c in sys.argv[3].split(',')]
m = np.isin(a, cols)
if len(sys.argv) > 4:                       # 調べる範囲 x0,y0,x1,y1
    x0, y0, x1, y1 = map(int, sys.argv[4].split(','))
    k = np.zeros_like(m); k[y0:y1, x0:x1] = 1; m &= k.astype(bool)
GAP = int(os.environ.get('GAP', '2'))
H, W = a.shape
seen = np.zeros_like(m); boxes = []
for y in range(H):
    for x in range(W):
        if not m[y, x] or seen[y, x]: continue
        st = [(y, x)]; seen[y, x] = 1; x0 = x1 = x; y0 = y1 = y
        while st:
            cy, cx = st.pop()
            x0 = min(x0, cx); x1 = max(x1, cx); y0 = min(y0, cy); y1 = max(y1, cy)
            for dy in (-1, 0, 1):
                for dx in range(-GAP, GAP + 1):
                    ny, nx = cy + dy, cx + dx
                    if 0 <= ny < H and 0 <= nx < W and m[ny, nx] and not seen[ny, nx]: seen[ny, nx] = 1; st.append((ny, nx))
        boxes.append((y0, x0, y1 + 1, x1 + 1))
for b in sorted(boxes):
    if (b[2] - b[0]) * (b[3] - b[1]) >= 4: print('x %3d-%3d y %3d-%3d' % (b[1], b[3], b[0], b[2]))
