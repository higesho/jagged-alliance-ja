# 訳の単位を分ける → work/chunks/cNNN.json  [{id, en, who, note, max}]
#   max: 訳文の上限（全角の字数。半角は 0.5 字）。第1作と英文が同じものは work/reuse.json に先に入れ、chunk には入れない
import sys, os, json, re, csv
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
CH = os.path.join(ROOT, 'work', 'chunks')
SKIP = re.compile(r'^(Member \d+ Bug|BUG!!!|Bug!!!|Quote \d+|\d+: |SECTOR \d+ - SIGN TEXT MISSING|\s*$)', re.I)
PER = {'AIM.EDT': (33, '面談（A.I.M. のビデオ面談・入札で雇い主に返事）'),
       'DAY.EDT': (44, '任務中（戦場での報告・独り言）'),
       'POST.EDT': (15, '契約・給料の交渉、辞めるとき')}

def mercs():
    rows = list(csv.DictReader(open(os.path.join(ROOT, 'text', 'style_mercs.tsv'), encoding='utf-8'), delimiter='\t'))
    return {int(r['no']): r for r in rows}

def who_line(M, i):
    r = M.get(i)
    if not r: return '傭兵（不明）'
    return '%s（%s、%s、一人称「%s」）口調: %s' % (r['nick_ja'], r['full_ja'], r['gender'], r['first_person'], r['tone'])

def main():
    os.makedirs(CH, exist_ok=True)
    for f in os.listdir(CH): os.remove(os.path.join(CH, f))
    M = mercs()
    ja1 = json.load(open(os.path.join(ROOT, 'work', 'ja1_map.json'), encoding='utf-8'))
    reuse = {}
    def old(en):
        return ja1.get(en, ja1.get(en.strip()))
    edt = json.load(open(os.path.join(ROOT, 'work', 'edt.json'), encoding='utf-8'))
    by = {}
    for x in edt: by.setdefault(x['file'], []).append(x)
    chunks = []
    def unit(id_, en, who, note, mx):
        if SKIP.match(en.strip('" ')): return None
        o = old(en)
        if o is not None: reuse[id_] = o; return None
        return dict(id=id_, en=en, who=who, note=note, max=mx)
    def eunit(x, who, note=''):
        return unit('%s#%d#%s' % (x['file'], x['rec'], x['field']), x['en'], who, note, (x['len'] - 1) // 2)
    # 傭兵: 2 人ずつ
    cur = []
    for i in range(71):
        for f, (n, note) in PER.items():
            for x in by[f]:
                if x['rec'] // n == i:
                    u = eunit(x, who_line(M, i), note)
                    if u: cur.append(u)
        if i % 2 == 1 or i == 70:
            if cur: chunks.append(cur)
            cur = []
    GUS = 'ガス・ターボールズ（任務の仲介人。一人称「俺」。威勢のいい田舎の親父、dang→ちくしょうめ。プレイヤーを「お前」「ウッディ」と呼ぶ）'
    gus = [u for u in (eunit(x, GUS, '任務の説明・結果の報告。並びは任務の順（ブリーフィング、勝ち・負け・引き分けの結果）') for x in by['GUS.EDT']) if u]
    for k in range(0, len(gus), 110): chunks.append(gus[k:k + 110])
    MICKY = 'ミッキー・オブライエン（流れの武器商人。一人称「わし」。アイルランド訛りの古風な商人口調、「〜でさあ」「旦那」）'
    chunks.append([u for u in (eunit(x, MICKY, '武器の売り買い・入札') for x in by['MICKY.EDT']) if u])
    chunks.append([u for u in (eunit(x, '品物の名前（name）と説明（desc）', 'name は品物名、desc は説明文') for x in by['INV.EDT']) if u]
                  + [u for u in (eunit(x, 'A.I.M. の傭兵紹介文（だ・である調）', '人名は style_mercs.tsv の表記') for x in by['BIO.EDT']) if u])
    cp = json.load(open(os.path.join(ROOT, 'work', 'cpn.json'), encoding='utf-8'))
    cpu = [u for u in (unit(x['id'], x['en'], 'キャンペーン・シナリオの任務の指示（簡潔な命令文・報告文、だ・である調）',
                            '人名（1〜2 語の固有名詞）はカタカナに。& は「と」、bldg. は「建物」、N./S./E./W. は「北/南/東/西」', 0) for x in cp) if u]
    for k in range(0, len(cpu), 90): chunks.append(cpu[k:k + 90])
    ex = json.load(open(os.path.join(ROOT, 'work', 'exe_units.json'), encoding='utf-8'))
    xs = []
    for x in ex:
        mx = 0 if x['kind'] == 'R' else x['slot'] // 2
        if x['mid']: mx = 10
        u = unit('X:%05x' % x['off'], x['en'], '画面の文字（ボタン・見出し・メッセージ。エディタや対戦の画面も含む）',
                 '並び順に意味あり（前後の文から用途を推測）', mx)
        if u: xs.append(u)
    for k in range(0, len(xs), 110): chunks.append(xs[k:k + 110])
    for k, c in enumerate(chunks):
        json.dump(c, open(os.path.join(CH, 'c%03d.json' % k), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
    json.dump(reuse, open(os.path.join(ROOT, 'work', 'reuse.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
    print(len(chunks), 'chunks', sum(len(c) for c in chunks), 'units', len(reuse), 'reused')

if __name__ == '__main__':
    main()
