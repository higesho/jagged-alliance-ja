# JA.EXE のデータ部の文字列と、それを指す参照（LE fixup）を一覧にする
#   python tools/strscan.py > work/strscan.txt
import sys, os, re, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from jdis import L, fixmap
m = bytes(L.mem[1])
INIT = L.objs[1]['np'] * 0x1000
refs = collections.defaultdict(list)          # data offset -> [site VA]
for site, tgt in fixmap.items():
    if 0x90000 <= tgt < 0x90000 + INIT: refs[tgt - 0x90000].append(site)
def strat(o):
    e = m.find(b'\0', o)
    return m[o:e]
def printable(s):
    return len(s) > 0 and all(32 <= c < 127 or c in (10, 13) for c in s)
if __name__ == '__main__':
    # 参照される場所ごと
    for o in sorted(refs):
        s = strat(o)
        mid = ''
        # 前の文字列の途中を指しているか
        if o > 0 and m[o - 1] != 0 and 32 <= m[o - 1] < 127: mid = ' MID'
        if printable(s):
            print('%05x n=%d%s %r' % (o, len(refs[o]), mid, s.decode('latin1')[:90]))
