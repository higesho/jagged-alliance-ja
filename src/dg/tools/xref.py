# 文字列（データ部）を参照するコードの場所を出す:  python tools/xref.py "EDT\\" ...
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from jdis import L, xrefs
m = bytes(L.mem[1])
for a in sys.argv[1:]:
    name = a.encode('latin1')
    o = m.find(name + b'\0')
    while o >= 0:
        # 先頭が前の文字列の続きでないか（直前が 0）も表示
        va = L.objs[1]['base'] + o
        print(repr(name), hex(va), 'prev=%02x' % m[o - 1], [hex(x) for x in xrefs(va)])
        o = m.find(name + b'\0', o + 1)
