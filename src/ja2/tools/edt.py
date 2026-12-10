import struct, os, glob
def dec(d):
    w = struct.unpack('<%dH'%(len(d)//2), d[:len(d)//2*2])
    return ''.join(chr(c-1 if c>33 else c) for c in w)
BAD = set('[\]^_`{@|}~')
def score(s, R):
    n = len(s)//(R//2); ok=0
    for i in range(n):
        seg = s[i*R//2:(i+1)*R//2]
        z = seg.find('\0')
        if z < 0: continue
        t = seg[:z]
        if t == '' or (sum(c in BAD for c in t) <= max(0,len(t)//40) and t[:1] not in BAD):
            ok += 1
    return ok/n if n else 0
def best_R(d):
    s = dec(d); L=len(d); res=[]
    for R in range(4, L+1, 2):
        if L % R: continue
        if L//R > 20000: continue
        sc = score(s, R)
        res.append((sc, R))
    return res
if __name__=='__main__':
    import sys
    for f in sys.argv[1:]:
        d=open(f,'rb').read()
        res=best_R(d)
        good=[R for sc,R in res if sc>=0.97]
        print(os.path.basename(f), len(d), 'minR', good[:3], 'top', sorted(res,reverse=True)[:3])

def clean(t):
    return t[:1] not in BAD and sum(c in BAD for c in t) <= len(t)//40
def fields(d, R, thr=0.97):
    s = dec(d); n = len(d)//R; W = R//2
    recs = [s[i*W:(i+1)*W] for i in range(n)]
    starts = [0]
    for o in range(1, W):
        prev = starts[-1]; ok = 0
        for r in recs:
            if '\0' in r[prev:o]:
                z = r.find('\0', o)
                if z >= 0 and clean(r[o:z]): ok += 1
        if ok >= thr*n:
            starts.append(o)
    return starts
