# work/out/*.json をまとめて text/edt_final.json と text/exe_final.json に。問題は work/check.txt に書く
#   優先: text/fixes.json（手直し）> work/out
import sys, os, json, re, glob, collections
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
TOK = re.compile(r'%[-+ #0-9.]*[sdcuSxXl]|%%|\$')
MARK = '\xb1\xb2\xb3\xb4\xb5|'

def fix(en, ja):
    ja = ja.strip('\r\n')
    if en[:1] != '"' and ja[:1] == '「' and ja[-1:] == '」' and ja.count('「') == 1: ja = ja[1:-1]
    if en[:1] != '"' and len(ja) > 1 and ja[0] == '"' and ja[-1] == '"': ja = ja[1:-1]
    ja = ''.join(chr(ord(c) - 0xfee0) if '０' <= c <= '９' or 'Ａ' <= c <= 'Ｚ' or 'ａ' <= c <= 'ｚ' else c for c in ja)
    ja = ja.replace('...', '……').replace('～', '〜')
    lead = len(en) - len(en.lstrip(' ')); trail = len(en) - len(en.rstrip(' '))
    ja = ' ' * lead + ja.strip(' ') + ' ' * trail
    return ja

def main():
    import make_patch as MP
    chunks = {}
    for cf in sorted(glob.glob(os.path.join(ROOT, 'work', 'chunks', 'c*.json'))):
        chunks[os.path.basename(cf)] = json.load(open(cf, encoding='utf-8'))
    fixes = json.load(open(os.path.join(ROOT, 'text', 'fixes.json'), encoding='utf-8')) if os.path.exists(os.path.join(ROOT, 'text', 'fixes.json')) else {}
    tr = {}; prob = []; units = {}
    for name, us in chunks.items():
        of = os.path.join(ROOT, 'work', 'out', name)
        out = {}
        if os.path.exists(of):
            try: out = json.load(open(of, encoding='utf-8'))
            except Exception as e: prob.append(('JSON が壊れている', name, str(e), '')); out = {}
        else:
            prob.append(('未訳のまま', name, '', ''))
        for u in us:
            i = u['id']; en = u['en']; units[i] = u
            ja = fixes.get(i, out.get(i))
            if ja is None:
                if out: prob.append(('抜け', i, en, ''))
                continue
            if any(0x7f <= ord(c) <= 0xb0 or 0xb6 <= ord(c) <= 0xff for c in en) and ja == en:
                tr[i] = ja; continue
            ja = fix(en, ja)
            if sorted(TOK.findall(en)) != sorted(TOK.findall(ja)): prob.append(('印が違う', i, en, ja))
            elif [t for t in TOK.findall(en) if t not in ('$', '%%')] != [t for t in TOK.findall(ja) if t not in ('$', '%%')] and en.count('%s') > 1:
                prob.append(('印の順が違う', i, en, ja))
            for m in MARK:
                if en.count(m) != ja.count(m): prob.append(('記号の数 ' + repr(m), i, en, ja)); break
            if u['max'] and len(ja) > u['max']: prob.append(('長すぎ %d>%d' % (len(ja), u['max']), i, en, ja))
            bad = []
            for c in ja:
                if ord(c) < 0x80 or c in MARK or 0x80 <= ord(c) <= 0xff: continue
                try: MP.jis(c); MP.glyph_m8(c)
                except Exception: bad.append(c)
            if bad: prob.append(('字形がない ' + ''.join(sorted(set(bad))), i, en, ja))
            eng = re.findall(r'[A-Za-z]{4,}', TOK.sub('', ja))
            eng = [w for w in eng if w not in ('MERC', 'AIM') and not re.fullmatch(r'[A-Z]+[0-9]*', w)]
            if eng and ja != en: prob.append(('英字が残る ' + ' '.join(eng[:4]), i, en, ja))
            tr[i] = ja
    # 書き出し
    src = {('%s@%d' % (x['file'], x['off'])): x for x in json.load(open(os.path.join(ROOT, 'text', 'src_edt.json'), encoding='utf-8'))}
    edt = [dict(file=x['file'], off=x['off'], jp=tr[i]) for i, x in src.items() if i in tr]
    ex = json.load(open(os.path.join(ROOT, 'work', 'exe_units.json'), encoding='utf-8'))
    exe = []
    for u in ex:
        i = 'X:%06x' % u['va']
        if i in tr:
            e = dict(va=u['va'], en=u['en'], jp=tr[i])
            if 'refs' in u: e['refs'] = u['refs']
            else: e['slot'] = u['slot']
            exe.append(e)
    # 抜き出しで省いた 1 字の単位など（text/exe_extra.json）
    xf = os.path.join(ROOT, 'text', 'exe_extra.json')
    if os.path.exists(xf):
        xs = json.load(open(xf, encoding='utf-8'))
        taken = {r for x in xs for r in x.get('refs', [])}
        for e in exe:   # 足した方が使う参照は、元の項目から外す
            if 'refs' in e: e['refs'] = [r for r in e['refs'] if r not in taken]
        exe += [{k: v for k, v in x.items() if k != 'note'} for x in xs]
    json.dump(edt, open(os.path.join(ROOT, 'text', 'edt_final.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
    json.dump(exe, open(os.path.join(ROOT, 'text', 'exe_final.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
    with open(os.path.join(ROOT, 'work', 'check.txt'), 'w', encoding='utf-8') as f:
        for p in prob: f.write('%s\t%s\t%r\t%s\n' % p)
    print(len(tr), 'translated (edt %d, exe %d);' % (len(edt), len(exe)), dict(collections.Counter(p[0].split(' ')[0] for p in prob)))

if __name__ == '__main__':
    main()
