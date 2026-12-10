# 見出しの候補に番号を振った拡大図: python tools/annot.py DAT NAME 色,色 [範囲] → work/imgv/annot_NAME.png
import sys, os, subprocess
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import numpy as np, jadat, imgjp
from PIL import Image, ImageDraw
d, mx, cnt, t = jadat.read(os.path.join(imgjp.GAME, 'DAT', sys.argv[1]))
e = [x for x in t if x[0].upper() == sys.argv[2].upper()][0]
a, pal = imgjp.pcx(d[e[1]:e[1] + e[2]])
out = subprocess.run([sys.executable, os.path.join(HERE, 'labels.py')] + sys.argv[1:], capture_output=True, text=True).stdout
P = np.array(pal[:768], dtype=np.uint8).reshape(256, 3)
k = 3
im = Image.fromarray(P[a].repeat(k, 0).repeat(k, 1)); dr = ImageDraw.Draw(im)
for i, line in enumerate(out.split('\n')):
    if not line.startswith('x'): continue
    import re; x0, x1, y0, y1 = map(int, re.findall(r'\d+', line))
    dr.rectangle([x0 * k - 1, y0 * k - 1, x1 * k, y1 * k], outline=(255, 0, 255))
    dr.text((x0 * k, y1 * k), str(i), fill=(0, 255, 0))
    print(i, line)
os.makedirs(os.path.join(imgjp.ROOT, 'work', 'imgv'), exist_ok=True)
im.save(os.path.join(imgjp.ROOT, 'work', 'imgv', 'annot_%s.png' % sys.argv[2].split('.')[0]))
