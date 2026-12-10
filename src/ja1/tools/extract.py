# JA.EXE のデータ部の文字列を全部書き出す → work/exe_all.tsv（off, 参照数, 種類, 文）
# 種類: R = 参照があり単独（訳を別の場所に置いて参照を付け替える）
#       A = 配列（参照がない、または参照のある文字列のすぐ後ろに参照のない文字列が続く）。表示の直前に置き換える
import sys, os, re
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import jstr as S
m = S.m
def strings():
    out = []
    for mm in re.finditer(rb'[\x20-\x7e\xb1\xb3\n\r]{2,}', m[:S.INIT]):
        o = mm.start(); s = mm.group()
        if m[mm.end()] != 0: continue
        # 4 バイト揃えの埋め草（ゴミ 1-3 バイト）が前に付いた文字列: 参照のある位置から始める
        for k in (1, 2, 3):
            if o + k in S.refs and len(s) > k:
                o += k; s = s[k:]; break
        else:
            if o % 4 and (o + (4 - o % 4)) < mm.end() and not S.refs.get(o) and len(s) > 4 - o % 4 and all(c == 0 for c in m[o - 1:o]) is False:
                k = 4 - o % 4; o += k; s = s[k:]
        out.append((o, s.decode('latin-1')))
    # 途中を指す参照も（その位置から）
    have = {o for o, _ in out}
    for o in S.refs:
        if o not in have and S.ok(S.strat(o)):
            out.append((o, S.strat(o).decode('latin-1')))
    return sorted(out)
def classify():
    st = strings()
    res = []
    for k, (o, s) in enumerate(st):
        n = len(S.refs.get(o, []))
        kind = 'R' if n else 'A'
        if n and k + 1 < len(st):
            o2, s2 = st[k + 1]
            gap = o2 - (o + len(s))
            if not S.refs.get(o2) and 1 <= gap <= 4 and all(c == 0 for c in m[o + len(s):o2]):
                kind = 'A'
        res.append((o, n, kind, s))
    # 配列の頭の後ろの文字列（参照なし）は A のまま
    return res
if __name__ == '__main__':
    with open(os.path.join(ROOT, 'work', 'exe_all.tsv'), 'w', encoding='utf-8') as f:
        for o, n, kind, s in classify():
            f.write('%05x\t%d\t%s\t%s\n' % (o, n, kind, s.replace('\\', '\\\\').replace('\n', '\\n').replace('\r', '\\r').replace('\t', '\\t')))
    print(sum(1 for _ in open(os.path.join(ROOT, 'work', 'exe_all.tsv'), encoding='utf-8')))
