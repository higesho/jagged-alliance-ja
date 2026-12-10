# work/out/*.json をまとめて text/tr.json に。問題は work/check.txt に書く
import sys, os, json, re, glob
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
TOK = re.compile(r'MEMBER|AMOUN|%[-0-9.]*[sdcu]|\$')
def width(s):
    return sum(0.5 if ord(c) < 0x80 or c in '\xb1\xb3' else 1 for c in s)
def fix(en, ja):
    ja = ja.strip()
    if en.strip().startswith('"') and ja.startswith('「') and ja.endswith('」') and ja.count('「') == 1:
        ja = ja[1:-1]
    if en.strip().startswith('"') and ja.startswith('"') and ja.endswith('"'):
        ja = ja[1:-1]
    # 全角の英数字は半角に
    ja = ''.join(chr(ord(c) - 0xfee0) if '０' <= c <= '９' or 'Ａ' <= c <= 'Ｚ' or 'ａ' <= c <= 'ｚ' else c for c in ja)
    ja = ja.replace('...', '……').replace('…', '…')
    # 英文の先頭・末尾の空白を保つ（文の部品）
    lead = len(en) - len(en.lstrip(' ')); trail = len(en) - len(en.rstrip(' '))
    if en.startswith('X:') is False:
        pass
    return ja, lead, trail
def main():
    import make_patch as MP
    fonts = MP.fonts()
    tr = {}; prob = []
    rp = os.path.join(ROOT, 'work', 'reuse.json')
    if os.path.exists(rp): tr.update(json.load(open(rp, encoding='utf-8')))      # 第1作と英文が同じもの
    old = MP.load_json('tr.json')
    for cf in sorted(glob.glob(os.path.join(ROOT, 'work', 'chunks', 'c*.json'))):
        units = json.load(open(cf, encoding='utf-8'))
        of = os.path.join(ROOT, 'work', 'out', os.path.basename(cf))
        if not os.path.exists(of):
            prob.append(('未訳のまま', os.path.basename(cf), '', ''))
            continue
        try: out = json.load(open(of, encoding='utf-8'))
        except Exception as e:
            prob.append(('JSON が壊れている', os.path.basename(cf), str(e), '')); continue
        for u in units:
            i = u['id']; en = u['en']
            if i not in out: prob.append(('抜け', i, en, '')); continue
            if any(0x7f <= ord(c) <= 0x9f for c in en): continue      # イワンのロシア語（ゲームの字体のキリル文字）はそのまま
            ja, lead, trail = fix(en, out[i])
            if i.startswith('X:'):
                if trail >= 2: trail = 0          # 字数をそろえる埋め草
                ja = ' ' * lead + ja.strip(' ') + ' ' * trail
            t1 = sorted(TOK.findall(en)); t2 = sorted(TOK.findall(ja))
            if t1 != t2: prob.append(('印が違う', i, en, ja))
            if en.count('\xb1') != ja.count('\xb1') and not i.startswith('X:'): prob.append(('改行の数', i, en, ja))
            if u['max'] and width(ja) > u['max']: prob.append(('長すぎ %g>%d' % (width(ja), u['max']), i, en, ja))
            bad = [c for c in ja if ord(c) >= 0x80 and c not in '\xb1\xb3' and (ord(c) not in fonts['s'] or ord(c) not in fonts['b'])]
            if bad: prob.append(('字形がない ' + ''.join(sorted(set(bad))), i, en, ja))
            eng = re.findall(r'[A-Za-z]{3,}', TOK.sub('', ja))
            if eng and ja != en: prob.append(('英字が残る ' + ' '.join(eng), i, en, ja))
            tr[i] = ja
    json.dump(tr, open(os.path.join(ROOT, 'text', 'tr.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=0, sort_keys=True)
    with open(os.path.join(ROOT, 'work', 'check.txt'), 'w', encoding='utf-8') as f:
        for p in prob: f.write('%s\t%s\t%r\t%s\n' % p)
    import collections
    print(len(tr), 'translated;', collections.Counter(p[0].split(' ')[0] for p in prob))
if __name__ == '__main__':
    main()
