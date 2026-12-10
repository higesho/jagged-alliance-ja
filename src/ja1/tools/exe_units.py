# 訳す exe の文字列を選ぶ → work/exe_units.json
#   [{off, en, refs, kind, slot}]  slot = その場で書き換えられる長さ（次の 0 でないバイトまで - 1）
import sys, os, json, re
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import jstr as S
from extract import classify
m = S.m
RANGES = [(0x0988, 0x0989), (0x0c6c, 0x0c6d), (0x641c, 0x6820), (0x6847, 0x9868), (0x99cf, 0xb5a0)]
EXCLUDE_TEXT = {
    'splash', 'clunk', 'snap', 'done', 'trav', 'inv', 'map', 'opt', 'abort', 'cont', 'exit', 'fire', 'gear',
    'useless', 'buried', 'jammed', 'click', 'Text ', 'Normal exit', '---END OF LIST---', 'S36 D9?', 'I-', 'M+',
    '456+1230.', 'Thanks for playing...\n',
}
CONSOLE = re.compile(r'\n$|^FATAL ERROR|^ERROR')
def slot(o, s):
    e = o + len(s)
    while e < len(m) and m[e] == 0: e += 1
    # 次の文字列の頭の埋め草（4 バイト揃えの前のゴミ）は使わない
    return e - o - 1
def units():
    out = []
    for o, n, kind, s in classify():
        if not any(a <= o < b for a, b in RANGES): continue
        if s in EXCLUDE_TEXT or CONSOLE.search(s): continue
        if not re.search('[A-Za-z]{2}', s): continue
        # 途中を指す参照があるか
        mid = [r for r in S.refs if o < r < o + len(s)]
        out.append(dict(off=o, en=s, refs=n, kind=kind, slot=slot(o, s), mid=len(mid)))
    return out
if __name__ == '__main__':
    u = units()
    json.dump(u, open(os.path.join(ROOT, 'work', 'exe_units.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
    print(len(u), 'A', sum(1 for x in u if x['kind'] == 'A'), 'mid', sum(1 for x in u if x['mid']))
    for x in u:
        if x['mid']: print('mid', hex(x['off']), x['en'])
