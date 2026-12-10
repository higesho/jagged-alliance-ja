# STI を PNG に書き出し、見比べ用の一覧（work/sti/sheet_*.png）を作る
#   python tools/sti_sheet.py Interface Laptop Loadscreens
import os, sys, struct, zlib
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
from sti import etrle_decode
from PIL import Image, ImageDraw

def load(path):
    d = open(path, 'rb').read()
    usize, csize, transp, flags, h, w = struct.unpack_from('<IIIIHH', d, 4)
    out = []
    if flags & 0x0008:
        nc, nsub = struct.unpack_from('<IH', d, 24)
        off = 64; pal = d[off:off + 768]; off += 768
        subs = []
        for i in range(nsub):
            so, ss, ox, oy, hh, ww = struct.unpack_from('<IIhhHH', d, off); off += 16
            subs.append((so, ss, ox, oy, hh, ww))
        data = d[off:]
        for so, ss, ox, oy, hh, ww in subs:
            if ww == 0 or hh == 0: out.append(None); continue
            raw = data[so:so + ss]
            px = etrle_decode(raw, ww, hh) if flags & 0x20 else raw[:ww * hh]
            im = Image.frombytes('P', (ww, hh), bytes(px)); im.putpalette(pal)
            out.append(im.convert('RGB'))
    elif flags & 0x0004:
        raw = d[64:64 + w * h * 2]
        if flags & 0x10: raw = zlib.decompress(d[64:])
        a = struct.unpack('<%dH' % (w * h), raw[:w * h * 2])
        im = Image.new('RGB', (w, h))
        im.putdata([(((c >> 11) & 31) << 3, ((c >> 5) & 63) << 2, (c & 31) << 3) for c in a])
        out.append(im)
    return out

def main():
    for sub in sys.argv[1:]:
        src = os.path.join(ROOT, 'orig', sub); dst = os.path.join(ROOT, 'work', 'sti', sub)
        os.makedirs(dst, exist_ok=True)
        tiles = []
        for f in sorted(os.listdir(src)):
            if not f.upper().endswith('.STI'): continue
            try: ims = load(os.path.join(src, f))
            except Exception as e: print('ERR', f, e); continue
            for i, im in enumerate(ims[:12]):
                if im is None: continue
                im.save(os.path.join(dst, '%s_%02d.png' % (f[:-4], i)))
                tiles.append(('%s:%d' % (f[:-4], i), im))
        # 一覧: 1 枚 1600 幅に縮小して並べる
        W = 1600; x = y = rowh = 0; sheet = Image.new('RGB', (W, 1200), (40, 40, 60)); dr = ImageDraw.Draw(sheet); k = 0
        def flush():
            nonlocal sheet, dr, k
            sheet.save(os.path.join(ROOT, 'work', 'sti', 'sheet_%s_%02d.png' % (sub, k))); k += 1
            sheet = Image.new('RGB', (W, 1200), (40, 40, 60)); dr = ImageDraw.Draw(sheet)
        for name, im in tiles:
            t = im.copy(); t.thumbnail((400, 300))
            if x + t.width > W: x = 0; y += rowh + 14; rowh = 0
            if y + t.height + 14 > 1200: flush(); x = y = rowh = 0
            sheet.paste(t, (x, y + 12)); dr.text((x, y), name, fill=(255, 255, 0))
            x += max(t.width, 90) + 6; rowh = max(rowh, t.height)
        flush()
        print(sub, len(tiles), 'tiles', k, 'sheets')

main()
