# text/names.json を作る: 英語の名前は work/profiles.json（Prof.dat のまま）、日本語は style_mercs.tsv と work/names_npc.tsv
import os, json, csv
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)

def main():
    prof = json.load(open(os.path.join(ROOT, 'work', 'profiles.json'), encoding='utf-8'))
    ja = {}
    for r in csv.DictReader(open(os.path.join(ROOT, 'text', 'style_mercs.tsv'), encoding='utf-8'), delimiter='\t'):
        if r['no'].strip().isdigit(): ja[int(r['no'])] = (r['full_ja'].strip(), r['nick_ja'].strip())
    for r in csv.DictReader(open(os.path.join(ROOT, 'work', 'names_npc.tsv'), encoding='utf-8'), delimiter='\t'):
        i = int(r['id'])
        if i not in ja: ja[i] = (r['jp_name'].strip(), r['jp_nick'].strip())
    out = []
    for p in prof:
        i = p['id']
        if i not in ja or (not p['name'] and not p['nick']): continue
        jn, jk = ja[i]
        if not jn: jn = p['name']
        if not jk: jk = p['nick']
        if jn == p['name'] and jk == p['nick']: continue
        assert len(jn) <= 29 and len(jk) <= 9, (i, jn, jk)
        out.append(dict(id=i, en_name=p['name'], en_nick=p['nick'], jp_name=jn, jp_nick=jk))
    json.dump(out, open(os.path.join(ROOT, 'text', 'names.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
    print(len(out), 'names')

main()
