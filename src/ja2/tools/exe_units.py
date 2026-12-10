# 画面の文字（exe の UTF-16 文字列）を訳の単位にする → work/exe_units.json
#   [{va, en, refs(list) | slot(int: その場に書く枠の字数), max}]
import os, sys, json, re
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LO, HI = 0x619000, 0x64ec00
# 範囲の外でも画面に出るもの
EXTRA = ["Can't hire more than 20 mercs.", 'Merc hire failed:  Either already hired or dislikes you.',
         'Transfer failed.  No funds available.', 'A departing merc has left their equipment in Omerta.',
         'A departing merc has left their equipment in Drassen.', 'Town holds you responsible for murder by rebels.',
         'Town holds you responsible for murder by enemy.', 'Enemy soldiers murdered a civilian. Town loyalty increases',
         'Civilian killed by friendly forces.', "You're being blamed for a death you didn't cause!", '%s stolen in %s!',
         'End Turn Auto Save', 'Through a window!', 'PRESS <ESC> TO EXIT', 'RUNTIME ERROR']

def junk(s):
    if not re.search('[A-Za-z]{2}', s): return True
    if re.search(r'[\x00-\x08\x0e-\x1f\x80-\xa0\xc0-\xff]', s) and not re.search('[éèêàçüöä]', s): return True
    return False

def main():
    d = sorted(json.load(open(os.path.join(ROOT, 'work', 'refs.json'), encoding='utf-8')), key=lambda x: x['va'])
    out = []
    for i, x in enumerate(d):
        va, en, refs = x['va'], x['en'], x['refs']
        inr = LO <= va < HI
        if not inr and en not in EXTRA: continue
        if not refs and re.match(r'^[a-zL](?=[A-Z%])', en):
            va += 2; en = en[1:]
        if junk(en): continue
        if en.startswith('\xa4\xa7') or en in ('Fc', 'fl') or en.startswith(chr(92)): continue
        u = dict(va=va, en=en)
        if refs:
            u['refs'] = refs; u['max'] = 0
        else:
            if not inr: continue
            nxt = d[i + 1]['va'] - va if i + 1 < len(d) else 0
            prv = va - d[i - 1]['va']
            slot = min(nxt, prv) if prv >= (len(en) + 1) * 2 else nxt
            slot = min(slot, 512) // 2
            if slot < len(en) + 1: continue
            u['slot'] = slot; u['max'] = slot - 1
        out.append(u)
    json.dump(out, open(os.path.join(ROOT, 'work', 'exe_units.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
    print(len(out), 'units', sum(len(u['en']) for u in out), 'chars', sum(1 for u in out if 'slot' in u), 'in place')

main()
