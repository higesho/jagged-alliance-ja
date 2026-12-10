# build/patch.bin: winmm.dll に埋め込むデータ（字形、EDT の訳、exe の文字列の訳）
import sys, os, json, struct
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)

def tag(s):  # MSVC の 'ABCD' と同じ値
    b = s.encode(); return (b[0] << 24) | (b[1] << 16) | (b[2] << 8) | b[3]
def fnv1a(b):
    h = 2166136261
    for c in b: h = ((h ^ c) * 16777619) & 0xffffffff
    return h

# ------------------------------------------------------------------ 字形
def bdf(path):
    g = {}; cur = None; rows = None; bbx = None
    for line in open(path, encoding='latin-1'):
        t = line.split()
        if not t: continue
        if t[0] == 'ENCODING': cur = int(t[1])
        elif t[0] == 'BBX': bbx = list(map(int, t[1:5]))
        elif t[0] == 'BITMAP': rows = []
        elif t[0] == 'ENDCHAR':
            if cur is not None and rows is not None: g[cur] = (bbx, rows)
            rows = None; cur = None
        elif rows is not None: rows.append((int(t[0], 16), len(t[0]) * 4))
    return g
def render(g, key, w, h, desc):
    if key not in g: return None
    img = [[0] * w for _ in range(h)]
    (bw, bh, bx, by), rows = g[key]
    top = h - desc - (by + bh)
    for r, (v, bits) in enumerate(rows):
        for x in range(bw):
            if v >> (bits - 1 - x) & 1:
                yy = top + r; xx = bx + x
                if 0 <= yy < h and 0 <= xx < w: img[yy][xx] = 1
    return img
_f = {}
def fonts():
    if not _f:
        _f['m'] = bdf(os.path.join(ROOT, 'font', 'misaki_gothic_2nd.bdf'))
        _f['k'] = bdf(os.path.join(ROOT, 'font', 'shnmk12.bdf'))
        _f['n'] = bdf(os.path.join(ROOT, 'font', 'k8x12.bdf'))
    return _f
def jis(ch):
    e = ch.encode('euc_jp')
    if len(e) != 2: raise KeyError('JIS にない字: %r U+%04X' % (ch, ord(ch)))
    return ((e[0] & 0x7f) << 8) | (e[1] & 0x7f)
def rows_bytes(img, w, bpr):
    out = b''
    for r in img:
        v = 0
        for x in range(w): v |= r[x] << (bpr * 8 - 1 - x)
        out += v.to_bytes(bpr, 'big')
    return out
def glyph_s12(ch):
    k = render(fonts()['k'], jis(ch), 12, 12, 2)
    if k is None: raise KeyError('東雲 12 に字がない: %r U+%04X' % (ch, ord(ch)))
    return rows_bytes(k, 12, 2)
def glyph_m8(ch):
    m = render(fonts()['m'], ord(ch), 8, 8, 1)
    if m is None: raise KeyError('美咲に字がない: %r U+%04X' % (ch, ord(ch)))
    return rows_bytes(m, 8, 1)

def glyph_n8(ch):
    # 幅の足りない所で使う 8x12 の細い字（無い字は空白 → DLL が普通の字を使う）
    n = render(fonts()['n'], ord(ch), 8, 12, 2)
    return rows_bytes(n or [[0] * 8 for _ in range(12)], 8, 1)

def is_jp(c):
    o = ord(c)
    return o >= 0x2000 and not (0xff61 <= o <= 0xff9f)

def build_glyphs(chars):
    codes = sorted(chars)
    body = struct.pack('<I', len(codes)) + b''.join(struct.pack('<H', c) for c in codes)
    while len(body) % 4: body += b'\0'
    sets = [(12, 12, 12, 2, glyph_s12), (8, 8, 8, 1, glyph_m8), (13, 8, 12, 1, glyph_n8)]
    body += struct.pack('<I', len(sets))
    for sid, w, h, bpr, fn in sets:
        data = b''.join(fn(chr(c)) for c in codes)
        body += bytes([sid, w, h, bpr]) + data
        while len(body) % 4: body += b'\0'
    return body

# ------------------------------------------------------------------ EDT
def build_edt(entries):
    # entries: [(file, off, jp)]
    pool = b''; ents = []
    for fn, off, jp in entries:
        h = fnv1a(fn.upper().replace('/', '\\').encode('latin-1'))
        ents.append((h, off, len(pool)))
        pool += jp.encode('utf-16-le') + b'\0\0'
    ents.sort()
    return struct.pack('<I', len(ents)) + b''.join(struct.pack('<III', *e) for e in ents) + pool

# ------------------------------------------------------------------ exe の文字列
def build_exe(entries):
    # entries: [(va, en, jp, refs)]
    pool = b''; ents = []; refs = []
    for va, en, jp, rr in entries:
        enb = en.encode('utf-16-le')
        jb = jp.encode('utf-16-le')
        cap = max(len(enb), len(jb))
        if isinstance(rr, int):      # その場に書く: rr は枠の字数
            ents.append(struct.pack('<IIIII', va, fnv1a(enb), len(pool), rr, 0))
        else:
            ents.append(struct.pack('<IIIII', va, fnv1a(enb), len(pool), len(refs), len(rr)))
            refs += rr
        pool += jb + b'\0' * (cap - len(jb) + 2)
        while len(pool) % 4: pool += b'\0'
    return (struct.pack('<III', len(ents), len(refs), len(pool)) + b''.join(ents) +
            b''.join(struct.pack('<I', r) for r in refs) + pool)

def build_names(names):
    # [{id, en_name, en_nick, jp_name, jp_nick}] → u32 n; {u32 id; wchar en_name[30], en_nick[10], jp_name[30], jp_nick[10]}
    def w(s, n):
        b = s.encode('utf-16-le')[:(n - 1) * 2]
        return b + b'\0' * (n * 2 - len(b))
    out = struct.pack('<I', len(names))
    for e in names:
        assert len(e['jp_name']) <= 29 and len(e['jp_nick']) <= 9, e
        out += struct.pack('<I', e['id']) + w(e['en_name'], 30) + w(e['en_nick'], 10) + w(e['jp_name'], 30) + w(e['jp_nick'], 10)
    return out

def build_subs(subs):
    # [{movie_frames, f0, f1, kind, rect:[x,y,w,h], text}] → u32 n; {frames,f0,f1,kind,x,y,w,h,textoff}; pool
    pool = b''; ents = b''
    for u in subs:
        x, y, w, h = u.get('rect', [0, 0, 0, 0])
        ents += struct.pack('<9I', u['frames'], u['f0'], u['f1'], u['kind'], x, y, w, h, len(pool))
        pool += u['text'].encode('utf-16-le') + b'\0\0'
    return struct.pack('<I', len(subs)) + ents + pool

def section(t, data):
    out = struct.pack('<II', tag(t), len(data)) + data
    while len(out) % 4: out += b'\0'
    return out

def main():
    exe_tr = json.load(open(os.path.join(ROOT, 'text', 'exe_final.json'), encoding='utf-8')) if os.path.exists(os.path.join(ROOT, 'text', 'exe_final.json')) else []
    edt_tr = json.load(open(os.path.join(ROOT, 'text', 'edt_final.json'), encoding='utf-8')) if os.path.exists(os.path.join(ROOT, 'text', 'edt_final.json')) else []
    chars = set()
    exe_ents = []
    for e in exe_tr:
        exe_ents.append((e['va'], e['en'], e['jp'], e['refs'] if e.get('refs') else e.get('slot', 0)))
        chars.update(ord(c) for c in e['jp'] if is_jp(c))
    edt_ents = []
    for e in edt_tr:
        edt_ents.append((e['file'], e['off'], e['jp']))
        chars.update(ord(c) for c in e['jp'] if is_jp(c))
    names = json.load(open(os.path.join(ROOT, 'text', 'names.json'), encoding='utf-8')) if os.path.exists(os.path.join(ROOT, 'text', 'names.json')) else []
    for e in names:
        chars.update(ord(c) for c in e['jp_name'] + e['jp_nick'] if is_jp(c))
    subs = json.load(open(os.path.join(ROOT, 'text', 'subs.json'), encoding='utf-8')) if os.path.exists(os.path.join(ROOT, 'text', 'subs.json')) else []
    for e in subs:
        chars.update(ord(c) for c in e['text'] if c != chr(10))
    chars.update(ord(c) for c in '日本語の字形です。')
    bad = []
    for c in sorted(chars):
        try: jis(chr(c)); glyph_m8(chr(c))
        except Exception as ex: bad.append(str(ex))
    if bad:
        print('\n'.join(bad[:50])); print('字形のない字', len(bad)); sys.exit(1)
    out = b'J2JP' + struct.pack('<I', 1)
    out += section('GLYF', build_glyphs(chars))
    out += section('EDTT', build_edt(edt_ents))
    out += section('EXES', build_exe(exe_ents))
    out += section('NAME', build_names(names))
    out += section('SUBT', build_subs(subs))
    ip = os.path.join(ROOT, 'build', 'imgp.bin')
    if os.path.exists(ip): out += section('IMGP', open(ip, 'rb').read())
    os.makedirs(os.path.join(ROOT, 'build'), exist_ok=True)
    open(os.path.join(ROOT, 'build', 'patch.bin'), 'wb').write(out)
    print('patch.bin', len(out), 'glyphs', len(chars), 'edt', len(edt_ents), 'exe', len(exe_ents))

if __name__ == '__main__':
    main()
