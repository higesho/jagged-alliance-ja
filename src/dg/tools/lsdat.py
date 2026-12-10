# DAT の中の絵の名前と大きさ: python tools/lsdat.py MAIN.DAT
import sys, os, io
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE); sys.path.insert(0, HERE)
import jadat
from PIL import Image
d, mx, cnt, ents = jadat.read(os.path.join(ROOT, '..', 'DAT', sys.argv[1]))
for e in ents:
    try: im = Image.open(io.BytesIO(d[e[1]:e[1] + e[2]])); print(e[0], im.size)
    except Exception: print(e[0], '-')
