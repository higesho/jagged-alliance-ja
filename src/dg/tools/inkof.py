# 枠の中と周り（3 点）の色の数を比べる: python tools/inkof.py DAT NAME x0,y0,x1,y1
import sys, os, collections
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import numpy as np, autolabel
a, pal = autolabel.load(sys.argv[1], sys.argv[2])
x0, y0, x1, y1 = map(int, sys.argv[3].split(','))
inn = collections.Counter(a[y0:y1, x0:x1].ravel().tolist())
ring = collections.Counter(np.concatenate([a[max(0, y0 - 3):y0, x0:x1].ravel(), a[y1:y1 + 3, x0:x1].ravel(),
                           a[y0:y1, max(0, x0 - 3):x0].ravel(), a[y0:y1, x1:x1 + 3].ravel()]).tolist())
for c, n in inn.most_common(14):
    print('%02x in %4d ring %4d rgb %s' % (c, n, ring.get(c, 0), pal[c * 3:c * 3 + 3]))
