# build/patch.bin: winmm.dll に埋め込むデータ（字形、訳文、プログラムの手直し、EDT の訳、表示の置き換え辞書）
import sys, os, json, struct, zlib
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import jstr as S
GAME = os.path.dirname(ROOT)
EXE = os.path.join(GAME, 'DG.EXE')
L = S.L
POOL_OFF = (L.objs[1]['vs'] + 0x1fff) & ~0xfff      # データ部（BSS とスタック）の後ろ
CB_BASE = 0x70
LOG = int(os.environ.get('JAJP_LOGLEVEL', '0'))
ADV = (8, 8, 9)          # 日本語 1 字の送り（字体 0 小, 1 中, 2 大）
GY = (0, -1, 0)          # 縦のずらし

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
        _f['s'] = bdf(os.path.join(ROOT, 'font', 'misaki_gothic_2nd.bdf'))
        _f['b'] = bdf(os.path.join(ROOT, 'font', 'k8x12.bdf'))
        _f['k'] = bdf(os.path.join(ROOT, 'font', 'shnmk12.bdf'))
    return _f
def jis(ch):
    e = ch.encode('euc_jp')
    if len(e) != 2: raise KeyError('JIS にない字: %r U+%04X' % (ch, ord(ch)))
    return ((e[0] & 0x7f) << 8) | (e[1] & 0x7f)
def shino_bytes(ch):
    # 東雲 12（12 行 x 2 バイト、左が上の桁）
    k = render(fonts()['k'], jis(ch), 12, 12, 2)
    if k is None: raise KeyError('東雲 12 に字がない: %r U+%04X' % (ch, ord(ch)))
    return b''.join(struct.pack('>H', sum(k[y][x] << (15 - x) for x in range(12))) for y in range(12))
def marker_codes(n):
    # 低い解像度の画面に描く 6x6 の目印（字ごとに違う 36 点、点の数は 16）。行ごとに 1 バイト、桁 c = 左から c 列目
    import random
    rnd = random.Random(20261210); seen = set(); out = bytearray()
    while len(seen) < n:
        bits = rnd.sample(range(36), 16); v = 0
        for b in bits: v |= 1 << b
        rows = [(v >> (6 * r)) & 63 for r in range(6)]
        if v in seen or min(rows) == 0 or len(set(rows)) < 4: continue
        seen.add(v); out += bytes(rows)
    return bytes(out)
def glyph_bytes(ch):
    f = fonts()
    s = render(f['s'], ord(ch), 8, 8, 1)
    b = render(f['b'], ord(ch), 8, 12, 2)
    if s is None or b is None: raise KeyError('字形がない: %r U+%04X' % (ch, ord(ch)))
    sm = bytes(sum(s[y][x] << (7 - x) for x in range(8)) for y in range(8))
    bg = b''.join(struct.pack('>H', sum(b[y][x] << (15 - x) for x in range(8))) for y in range(12))
    return sm, bg

NOSTART = set('、。，．・：；？！ー）」』】〕〉》’”ぁぃぅぇぉっゃゅょゎァィゥェォッャュョヮヵヶ々〜…‥')
NOEND = set('（「『【〔〈《‘“')
FW = {chr(0xff01 + i): chr(0x21 + i) for i in range(94)}

class Enc:
    def __init__(s): s.chars = []; s.idx = {}
    def code(s, ch):
        if ch not in s.idx:
            s.idx[ch] = len(s.chars); s.chars.append(ch)
            assert len(s.chars) <= 63 * 94
        i = s.idx[ch]
        return bytes([0xc0 + i // 94, 0xa1 + i % 94])
    def encode(s, text):
        out = bytearray(); raw = False
        for ch in text:
            if raw or ch in '±³':          # 改行の印・色の指定（と色の番号）はそのまま
                out.append(ord(ch)); raw = ch == '³'; continue
            if ch in FW and FW[ch].isalnum(): ch = FW[ch]
            if ord(ch) < 0x80:
                out += ch.encode('latin-1'); continue
            out += s.code(ch)
        return bytes(out)
ENC = Enc()

# ------------------------------------------------------------------ プログラム
def file_off(oi, off):
    o = L.objs[oi]
    pn, fl = L.pages[o['pi'] - 1 + off // L.psize]
    return L.datapages + (pn - 1) * L.psize + off % L.psize
def exe_section(d, pool_len):
    recs = []
    vs = (POOL_OFF + ((pool_len + 15) & ~15) + 0x1000 + 0xfff) & ~0xfff     # 訳文の置き場 + 折り返しの訳の置き場（1KB x 4）
    recs.append((L.objtab + 24, struct.pack('<I', vs)))      # データ部の大きさ
    fo = file_off(0, 0x80910)
    assert d[fo:fo + 4] == bytes.fromhex('fb83e4fc'), d[fo:fo + 4]
    recs.append((fo, b'\xfe\x38\xff\xff'))
    out = struct.pack('<II', len(d), zlib.crc32(d) & 0xffffffff)
    for o, b in recs:
        out += struct.pack('<II', o, len(b)) + b + b'\0' * ((-len(b)) % 4)
    return out

def name16(n):
    b = n.encode('latin-1'); return b + b'\0' * (16 - len(b))

def load_json(name):
    p = os.path.join(ROOT, 'text', name)
    return json.load(open(p, encoding='utf-8')) if os.path.exists(p) else {}

def fnv(b):
    h = 2166136261
    for c in b: h = ((h ^ c) * 16777619) & 0xffffffff
    return h
def dict_sect(d):
    """英文 → 訳 の表（英文の末尾の空白は除く）。fnv の順"""
    items = {}
    for en, ja in d.items():
        k = en.rstrip(' ').encode('latin-1')
        h = fnv(k)
        assert h not in items or items[h][0] == k, ('fnv がぶつかる', en)
        items[h] = (k, ENC.encode(ja) + b'\0')
    pool = bytearray(); tab = []
    for h in sorted(items):
        tab.append((h, len(pool))); pool += items[h][1]
    return struct.pack('<I', len(tab)) + b''.join(struct.pack('<II', h, o) for h, o in tab) + bytes(pool)

# EDT: (ファイル名, 区切りの長さ, 欄 [(位置, 長さ)] を返す関数)
def edt_sections(tr):
    import edt
    out = []
    for name, recs in edt.translated(tr, ENC):
        od = open(edt.path(name), 'rb').read()
        sec = name16(name) + struct.pack('<IIII', len(od), zlib.crc32(od) & 0xffffffff, 0, len(recs))
        for pos, flen, by in recs:
            assert len(by) <= flen, (name, pos, len(by), flen)
            sec += struct.pack('<III', pos, flen, len(by)) + by + b'\0' * ((-len(by)) % 4)
        out.append((b'E', sec))
    return out

def load_tr():
    tr = load_json('tr.json'); tr.update(load_json('fixes.json'))
    return tr

def names():
    """表示の直前に置き換える名前（傭兵のあだ名・氏名など）"""
    import csv
    nm = {}
    for r in csv.DictReader(open(os.path.join(ROOT, 'text', 'style_mercs.tsv'), encoding='utf-8'), delimiter='	'):
        nm[r['nick_en']] = r['nick_ja']
        if r['full_en'] != r['nick_en']: nm[r['full_en']] = r['full_ja']
    nm.update(load_json('names.json'))
    return nm

def exe_strings(tr):
    units = json.load(open(os.path.join(ROOT, 'work', 'exe_units.json'), encoding='utf-8'))
    pool = bytearray(); recs = []; inplace = []; dic = {}; warn = []
    for u in units:
        t = tr.get('X:%05x' % u['off'])
        if t is None or t == u['en']: continue
        off = u['off']; en = u['en']
        b = ENC.encode(t)
        mids = sorted(r - off for r in S.refs if off < r < off + len(en))
        if mids:
            k = mids[0]
            if len(b) > k: warn.append(('mid', en, t)); continue
            inplace.append((off, b' ' * (k - len(b)) + b))
        elif len(b) <= u['slot']:
            inplace.append((off, b + b'\0'))
        elif u['kind'] == 'R':
            sites = S.refs.get(off, [])
            recs.append((len(pool), off, [(0x80000000 | so) if oi == 1 else so for oi, so in sites]))
            pool += b + b'\0'
        else:
            dic[en] = t; warn.append(('dict', en, t))
    sect = struct.pack('<II', len(recs), len(pool)) + bytes(pool) + b'\0' * ((-len(pool)) % 4)
    for po, oo, sites in recs:
        sect += struct.pack('<III', po, oo, len(sites)) + b''.join(struct.pack('<I', x) for x in sites)
    sect += struct.pack('<I', len(inplace))
    for off, b in inplace:
        sect += struct.pack('<II', off, len(b)) + b + b'\0' * ((-len(b)) % 4)
    if warn:
        with open(os.path.join(ROOT, 'work', 'exe_warn.txt'), 'w', encoding='utf-8') as f:
            for w in warn: f.write('%s\t%r\t%s\n' % w)
    return sect, len(pool), dic, len(recs), len(inplace), len(warn)

def main():
    d = open(EXE, 'rb').read()
    tr = load_tr()
    sect_s, plen, dic, nrel, ninp, nwarn = exe_strings(tr)
    edts = [] if os.environ.get('NO_EDT') else edt_sections(tr)
    import csv
    for r in csv.DictReader(open(os.path.join(ROOT, 'text', 'style_mercs.tsv'), encoding='utf-8'), delimiter='	'):
        dic[r['nick_en'].lower()] = r['nick_ja']        # 戦場の顔の下の名前（小文字で持っている）
    cp = os.path.join(ROOT, 'work', 'cpn.json')
    if os.path.exists(cp):                                  # キャンペーン・シナリオの任務の文（文全体を表示の直前に置き換える）
        for x in json.load(open(cp, encoding='utf-8')):
            t = tr.get(x['id'])
            if t and t != x['en']:
                dic[x['en']] = t
                dic.setdefault(x['en'].upper(), t)       # シナリオの一覧は大文字にしてから描く
                if 30 < len(x['en']) <= 40:              # 題は 30 字で切って描かれる
                    dic.setdefault(x['en'][:30], t); dic.setdefault(x['en'][:30].upper(), t)
    dic.update(load_json('dict.json'))
    sect_d = dict_sect(dic)
    nm = names()
    sect_n = dict_sect(nm)
    lens = sorted({len(k.encode('latin-1')) for k in nm}, reverse=True)
    sect_l = struct.pack('<I', len(lens)) + bytes(lens)
    import imgjp
    img_secs, _ = ([], None) if os.environ.get('NO_IMG') else imgjp.sections(ENC)
    # 字形（最後に。辞書と EDT と絵の字も含める）
    sm = bytearray(); bg = bytearray()
    for ch in ENC.chars:
        a, b = glyph_bytes(ch); sm += a; bg += b
    flags = bytes((1 if c in NOSTART else 0) | (2 if c in NOEND else 0) for c in ENC.chars)
    sk = b''.join(shino_bytes(ch) for ch in ENC.chars)
    sect_f = struct.pack('<I', len(ENC.chars)) + bytes(sm) + bytes(bg) + flags + sk + marker_codes(len(ENC.chars))
    sect_p = struct.pack('<9i', CB_BASE, LOG, ADV[0], ADV[1], ADV[2], GY[0], GY[1], GY[2], POOL_OFF)
    sect_x = name16('DG.EXE') + exe_section(d, plen)
    # 網目で暗くなるボタンの字（戦場の上の帯・エディタの右の列）: 目印でなく点の字で直に描く。ゲームが描く時の生の字の並び
    units = json.load(open(os.path.join(ROOT, 'work', 'exe_units.json'), encoding='utf-8'))
    raws = [w.encode('latin-1') for w in load_json('dict.json')]
    for u in units:
        if 0xbc25 <= u['off'] <= 0xbc91:
            t = tr.get('X:%05x' % u['off'])
            raws.append(ENC.encode(t) if t and len(ENC.encode(t)) <= u['slot'] else u['en'].encode('latin-1'))
    sect_r = struct.pack('<I', len(raws)) + b''.join(r + bytes(1) for r in raws)
    sects = [(b'P', sect_p), (b'F', sect_f), (b'S', sect_s), (b'D', sect_d), (b'N', sect_n), (b'L', sect_l), (b'R', sect_r), (b'X', sect_x)] + edts + img_secs
    out = b'JAJP' + struct.pack('<II', 1, len(sects))
    for t, b in sects:
        b = b + b'\0' * ((-len(b)) % 4)
        out += struct.pack('<II', struct.unpack('<I', t + b'\0' * 3)[0], len(b)) + b
    os.makedirs(os.path.join(ROOT, 'build'), exist_ok=True)
    open(os.path.join(ROOT, 'build', 'patch.bin'), 'wb').write(out)
    print('exe: relocated', nrel, 'in place', ninp, 'warn', nwarn, '| edt files', len(edts), '| dict', len(dic), 'names', len(nm),
          '| images', len(img_secs) - 1 if img_secs else 0, '| glyphs', len(ENC.chars), 'blob', len(out))

if __name__ == '__main__':
    main()
