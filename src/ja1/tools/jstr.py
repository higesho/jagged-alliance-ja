# JA.EXE のデータ部の文字列と、その参照（fixup の場所）
#   all_strings(): [(データ部オフセット, 文字列)]   refs: {データ部オフセット: [(obj番号 0/1, obj内オフセット)]}
import sys, os, collections
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from jdis import L, fixmap
DBASE = L.objs[1]['base']; CBASE = L.objs[0]['base']
m = bytes(L.mem[1])
INIT = L.objs[1]['np'] * 0x1000
refs = collections.defaultdict(list)
for site, tgt in fixmap.items():
    if DBASE <= tgt < DBASE + INIT:
        if site >= DBASE: refs[tgt - DBASE].append((1, site - DBASE))
        else: refs[tgt - DBASE].append((0, site - CBASE))
def strat(o):
    e = m.find(b'\0', o)
    return m[o:e]
def ok(s):
    return len(s) > 0 and all(32 <= c < 127 or c in (10, 13) for c in s)
def all_strings():
    out = []
    for o in sorted(refs):
        s = strat(o)
        if ok(s): out.append((o, s.decode('latin-1')))
    return out
