# EDT（台詞・字幕・品物・経歴）の読み書き
#   python tools/edt.py dump   → work/edt.json  [{file, rec, field, pos, len, en}]
# 文は 0x20 と 0 以外を +1 して入っている。欄の残りはでたらめな埋め草。
import sys, os, json
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
GAME = os.path.dirname(ROOT)
# ファイル: (1 件の長さ, [(欄の名前, 位置, 長さ)], 暗号化)
LAYOUT = {
    'INVQUOTE.EDT': (270, [('name', 0, 30), ('desc', 30, 240)], True),
    'BIOQUOTE.EDT': (320, [('bio', 0, 320)], True),
    'NEWPROF.EDT': (90, [('nick', 0, 7), ('full', 10, 28)], False),
}
for f in ('AIMQUOTE', 'BREQUOTE', 'DAYQUOTE', 'INTQUOTE', 'JACQUOTE', 'NATQUOTE', 'PSTQUOTE', 'QSTQUOTE',
          'SANQUOTE', 'SIGQUOTE', 'WALQUOTE'):
    LAYOUT[f + '.EDT'] = (200, [('q', 0, 200)], True)

def path(name): return os.path.join(GAME, 'EDT', name)
def dec(b): return bytes(c if c in (0, 32) else c - 1 for c in b)
def enc(b): return bytes(c if c in (0, 32) else c + 1 for c in b)

def fields():
    """(file, rec, field, pos, flen, en)"""
    out = []
    for name, (rl, fl, crypt) in LAYOUT.items():
        d = open(path(name), 'rb').read()
        assert len(d) % rl == 0, (name, len(d), rl)
        for i in range(len(d) // rl):
            for fn, fo, flen in fl:
                pos = i * rl + fo
                raw = d[pos:pos + flen]
                t = dec(raw) if crypt else raw
                t = t.split(b'\0')[0]
                out.append((name, i, fn, pos, flen, t.decode('latin-1')))
    return out

def translated(tr, ENC):
    """make_patch 用: [(file, [(pos, flen, bytes)])]。訳は ja.json（英文が鍵）か edt_ja.json（file#rec#field が鍵）"""
    by = {}
    over = []
    for name, i, fn, pos, flen, en in fields():
        if name == 'NEWPROF.EDT': continue         # 名前は表示の直前に置き換える（欄が短い）
        key = '%s#%d#%s' % (name, i, fn)
        t = tr.get(key, tr.get(en)) if en.strip() else None
        if t is None or t == en: continue
        b = ENC.encode(t)
        crypt = LAYOUT[name][2]
        if crypt: b = enc(b)
        if len(b) > flen - 1:
            over.append((key, len(b), flen)); continue
        by.setdefault(name, []).append((pos, flen, b + b'\0'))
    if over:
        with open(os.path.join(ROOT, 'work', 'edt_over.txt'), 'w', encoding='utf-8') as f:
            for x in over: f.write('%s %d > %d\n' % x)
        print('EDT 長すぎ', len(over))
    return sorted(by.items())

if __name__ == '__main__':
    if sys.argv[1:] == ['dump']:
        out = [dict(file=a, rec=b, field=c, pos=d, len=e, en=f) for a, b, c, d, e, f in fields()]
        json.dump(out, open(os.path.join(ROOT, 'work', 'edt.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
        import collections
        c = collections.Counter(x['file'] for x in out if x['en'].strip())
        mx = collections.defaultdict(int)
        for x in out: mx[x['file'], x['field']] = max(mx[x['file'], x['field']], len(x['en']))
        print(c); print(dict(mx))
        bad = [x for x in out if any(not (32 <= ord(ch) < 127) for ch in x['en'])]
        print('非表示文字を含む', len(bad))
        for x in bad[:20]: print(x['file'], x['rec'], x['field'], repr(x['en'][:80]))
