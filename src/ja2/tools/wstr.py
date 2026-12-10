import sys, re, struct, json, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pe import Img
im = Img(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..','ja2.exe'))
def scan():
    n,b,vs,rs = im.sec('.data')
    raw = bytes(im.img[b-im.base:b-im.base+rs])
    out = []
    # UTF-16 strings aligned to 2, chars in printable latin-1 + some codes (177-181 control, 0x0a)
    for m in re.finditer(rb'(?:(?:[\x09\x0a\x0d\x20-\x7e\xa0-\xff])\x00){2,}\x00\x00', raw):
        if m.start() % 2: continue
        va = b + m.start()
        s = m.group()[:-2].decode('utf-16-le')
        out.append((va, s))
    return out
def refs():
    # all dword values in .data and .text that equal some address
    res = {}
    for nm in ('.data', '.text', '.rdata'):
        n,b,vs,rs = im.sec(nm)
        raw = bytes(im.img[b-im.base:b-im.base+min(vs,rs)])
        for i in range(0, len(raw)-3, 1 if nm=='.text' else 4):
            v = struct.unpack_from('<I', raw, i)[0]
            if 0x5fd000 <= v < 0x6f0000:
                res.setdefault(v, []).append((nm, b+i))
    return res
if __name__ == '__main__':
    S = scan(); R = refs()
    tot=0; withref=0; data=[]
    for va, s in S:
        r = R.get(va, [])
        if r: withref += 1
        data.append(dict(va=va, s=s, refs=[(a,b) for a,b in r]))
    print(len(S), 'with refs', withref)
    json.dump(data, open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','work','wstr.json'),'w',encoding='utf-8'), ensure_ascii=False, indent=0)
