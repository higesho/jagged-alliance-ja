# EDT の全文を text/src_edt.json に抜き出す
# 各項目: file（ゲームが開くパス、大文字）, off（バイト位置）, max（字数の上限）, en, grp（訳の束ね）, spk（話し手）, idx
import os, sys, json, glob, re, struct
sys.path.insert(0, os.path.dirname(__file__))
from edt import dec

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ORIG = os.path.join(ROOT, 'orig')
GAME = os.path.dirname(ROOT)
BS = chr(92)

# ファイル名: (記録の大きさ, 欄の始まり（wchar）)
BIN = {
    'AIMBIOS': (1120, [0, 400]), 'AIMHIST': (800, [0]), 'AIMPOL': (800, [0]), 'ALUMNAME': (160, [0]),
    'ALUMNI': (640, [0]), 'BRAYDESC': (800, [0, 80]), 'CREDITS': (160, [0]), 'EMAIL': (640, [0]),
    'FILES': (800, [0]), 'FLOWERCARD': (800, [0]), 'FLOWERDESC': (480, [0]),
    'HELP': (1280, [0]), 'IMPASS': (640, [0]), 'IMPTEXT': (800, [0]), 'INSURANCEMULTI': (800, [0]),
    'INSURANCESINGLE': (160, [0]), 'ITEMDESC': (800, [0, 80, 160]), 'MERCBIOS': (1120, [0, 400]),
    'QUESTS': (160, [0]), 'RIS': (800, [0]),
}

ROT = [132, 235, 125, 99, 15, 220, 140, 89, 205, 132, 254, 144, 217, 78, 156, 58, 215, 76, 163, 187, 55, 49, 65, 48,
       156, 140, 201, 68, 184, 13, 45, 69, 102, 185, 122, 225, 23, 250, 160, 220, 114, 240, 64, 175, 47, 233]

def prof_dec(r):
    out = bytearray(); last = 0; k = 0
    for b in r:
        out.append((b - last - ROT[k]) & 255); last = b; k = (k + 1) % 46
    return bytes(out)

def profiles():
    p = os.path.join(GAME, 'Data', 'BinaryData', 'Prof.dat')
    if not os.path.exists(p): p = os.path.join(ORIG, 'Binarydata', 'PROF.DAT')
    d = open(p, 'rb').read(); R = 716; res = []
    for i in range(len(d) // R):
        r = prof_dec(d[i * R:(i + 1) * R])
        name = r[0:60].decode('utf-16-le', 'replace').split('\0')[0]
        nick = r[60:80].decode('utf-16-le', 'replace').split('\0')[0]
        res.append((name, nick))
    return res

def read(path, loose=None):
    if loose and os.path.exists(loose): return open(loose, 'rb').read()
    return open(path, 'rb').read()

def recs(d, R, starts, maxlen_next=True):
    s = dec(d); W = R // 2; n = len(d) // R
    for i in range(n):
        r = s[i * W:(i + 1) * W]
        for k, st in enumerate(starts):
            end = starts[k + 1] if k + 1 < len(starts) else W
            t = r[st:end].split('\0')[0]
            yield i, k, (i * R + st * 2), end - st - 1, t

def main():
    prof = profiles()
    json.dump([{'id': i, 'name': a, 'nick': b} for i, (a, b) in enumerate(prof)],
              open(os.path.join(ROOT, 'work', 'profiles.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
    out = []
    def add(file, off, mx, en, grp, spk, idx):
        if not en.strip(): return
        out.append(dict(file=file, off=off, max=mx, en=en, grp=grp, spk=spk, idx=idx))
    for name, (R, st) in BIN.items():
        f = os.path.join(ORIG, 'Binarydata', name + '.EDT')
        d = read(f)
        for i, k, off, mx, t in recs(d, R, st):
            add('BINARYDATA' + BS + name + '.EDT', off, mx, t, name, '', '%d.%d' % (i, k))
    # 傭兵・NPC の台詞
    for f in sorted(glob.glob(os.path.join(ORIG, 'Mercedt', '*.EDT'))):
        b = os.path.basename(f).upper()
        if not re.fullmatch(r'\d{3}\.EDT', b): continue
        pid = int(b[:3])
        if pid >= 170: continue
        d = read(f, os.path.join(GAME, 'Data', 'Mercedt', b.lower()))
        spk = prof[pid][1] if pid < len(prof) else ''
        for i, k, off, mx, t in recs(d, 480, [0]):
            add('MERCEDT' + BS + b, off, mx, t, 'M%03d' % pid, spk, str(i))
    for f in sorted(glob.glob(os.path.join(ORIG, 'Npcdata', '*.EDT'))):
        b = os.path.basename(f).upper()
        m = re.fullmatch(r'(D_)?(\d{3})\.EDT', b)
        if m:
            pid = int(m.group(2)); spk = prof[pid][1] if pid < len(prof) else ''
            grp = ('D' if m.group(1) else 'N') + '%03d' % pid
            R = 480
        elif re.fullmatch(r'CIV\d\d\.EDT', b):
            spk = '市民'; grp = b[:-4]; R = 320
        elif re.fullmatch(r'[A-P]\d{1,2}\.EDT', b):
            spk = '市民'; grp = 'S' + b[:-4]; R = 320
        else:
            continue
        loose = os.path.join(GAME, 'Data', 'NpcData', b[:-4] + '.edt')
        d = read(f, loose)
        for i, k, off, mx, t in recs(d, R, [0]):
            add('NPCDATA' + BS + b, off, mx, t, grp, spk, str(i))
    json.dump(out, open(os.path.join(ROOT, 'text', 'src_edt.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
    from collections import Counter
    c = Counter(); n = Counter()
    for e in out:
        g = e['grp'][0] if e['grp'][0] in 'MNDS' or e['grp'].startswith('CIV') else e['grp']
        c[g] += len(e['en']); n[g] += 1
    for g in sorted(c): print(g, n[g], c[g])
    print('total', len(out), sum(len(e['en']) for e in out))

main()
