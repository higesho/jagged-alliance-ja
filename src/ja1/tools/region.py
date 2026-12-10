# 絵の一部を 16 進で見る: python tools/region.py DAT NAME x0 y0 x1 y1
import sys, os
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import jadat, imgjp
from collections import Counter
d, mx, cnt, t = jadat.read(os.path.join(imgjp.GAME, 'DAT', sys.argv[1]))
e = [x for x in t if x[0].upper() == sys.argv[2].upper()][0]
a, pal = imgjp.pcx(d[e[1]:e[1] + e[2]])
x0, y0, x1, y1 = map(int, sys.argv[3:7])
print('size', a.shape[1], a.shape[0])
for y in range(y0, y1): print('%3d ' % y + ''.join('%02x' % v for v in a[y, x0:x1]))
for c, n in Counter(a[y0:y1, x0:x1].ravel().tolist()).most_common(12): print(hex(c), n, pal[c * 3:c * 3 + 3])
