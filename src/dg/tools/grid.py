# 絵を 3 倍にして 10 点ごとの目盛りを付ける → work/grid/DAT_NAME.png
#   python tools/grid.py DAT NAME [x0,y0,x1,y1]
import sys, os
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE); sys.path.insert(0, HERE)
from PIL import Image, ImageDraw
import autolabel
dat, name = sys.argv[1], sys.argv[2]
a, pal = autolabel.load(dat, name)
x0, y0, x1, y1 = map(int, sys.argv[3].split(',')) if len(sys.argv) > 3 else (0, 0, a.shape[1], a.shape[0])
im = Image.fromarray(a[y0:y1, x0:x1], 'P'); im.putpalette(pal); im = im.convert('RGB')
S = 3 if (x1 - x0) > 200 else 4
W, H = (x1 - x0) * S, (y1 - y0) * S
im = im.resize((W, H), Image.NEAREST)
big = Image.new('RGB', (W + 30, H + 14), (0, 0, 0)); big.paste(im, (30, 14))
dr = ImageDraw.Draw(big)
for x in range((x0 + 9) // 10 * 10, x1, 10):
    X = 30 + (x - x0) * S
    dr.line([X, 14, X, H + 14], fill=(255, 0, 255) if x % 50 == 0 else (90, 0, 90))
    if x % 20 == 0: dr.text((X - 6, 1), str(x), fill=(255, 255, 0))
for y in range((y0 + 9) // 10 * 10, y1, 10):
    Y = 14 + (y - y0) * S
    dr.line([30, Y, W + 30, Y], fill=(255, 0, 255) if y % 50 == 0 else (90, 0, 90))
    dr.text((1, Y - 5), str(y), fill=(255, 255, 0))
os.makedirs(os.path.join(ROOT, 'work', 'grid'), exist_ok=True)
out = os.path.join(ROOT, 'work', 'grid', '%s_%s.png' % (dat.split('.')[0], name.split('.')[0]))
big.save(out); print(out, a.shape)
