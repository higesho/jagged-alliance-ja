# キャンペーン（CAMPAIGN\*.CPN）とシナリオ（SCENARIO\*.SCN）の任務の文を取り出す → work/cpn.json
#   文は表示の直前に文全体を辞書で置き換える（ファイルは書き換えない）。id は C:<英文の fnv>
import os, re, json, glob
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE); GAME = os.path.dirname(ROOT)

def fnv(b):
    h = 2166136261
    for c in b: h = ((h ^ c) * 16777619) & 0xffffffff
    return h

PAT = re.compile(rb'(?<=[\x00-\x1f])[A-Z"\'(][\x20-\x7e]{3,}(?=\x00)')
def strings():
    seen = {}
    for f in sorted(glob.glob(os.path.join(GAME, 'CAMPAIGN', '*.CPN')) + glob.glob(os.path.join(GAME, 'SCENARIO', '*.SCN'))):
        d = open(f, 'rb').read()
        e = d.find(b'\x00', 4)                                 # 4 バイト目からは題（一覧に出る。大文字だけ・小文字で始まるものもある）
        if 4 < e < 80:
            t = d[4:e].decode('latin-1').rstrip(' ')
            if re.search(r'[A-Za-z]{2}', t): seen.setdefault(t, os.path.basename(f))
        if f.upper().endswith('.SCN'):                         # 36 バイト目からはファイルの説明（小文字で始まるものもある）
            e = d.find(b'\x00', 36)
            t = d[36:e].decode('latin-1').rstrip(' ')
            if 36 < e < 400 and re.search(r'[a-z]{2}', t): seen.setdefault(t, os.path.basename(f))
        for m in PAT.finditer(d):
            s = m.group()
            if re.match(rb'^[\w-]+\.(SCN|CPN)$', s, re.I): continue
            if not re.search(rb'[a-z]{2}', s): continue          # 暗号のような文字列・略号は除く
            if b' ' not in s.strip() and len(s) < 4: continue
            en = s.decode('latin-1').rstrip(' ')
            seen.setdefault(en, os.path.basename(f))
    return seen

def main():
    out = [dict(id='C:%08x' % fnv(en.encode('latin-1')), en=en, file=f) for en, f in strings().items()]
    json.dump(out, open(os.path.join(ROOT, 'work', 'cpn.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
    print(len(out), 'strings')

if __name__ == '__main__':
    main()
