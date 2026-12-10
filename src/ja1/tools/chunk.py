# 訳の単位を分ける → work/chunks/cNNN.json  [{id, en, who, note, max}]
#   max: 訳文の上限（全角の字数。半角は 0.5 字）
import sys, os, json, re, csv
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
CH = os.path.join(ROOT, 'work', 'chunks')
SKIP = re.compile(r'^(Member \d+ Bug|BUG!!!|Bug!!!|Quote \d+|SECTOR \d+ - SIGN TEXT MISSING|\s*$)', re.I)

def mercs():
    rows = list(csv.DictReader(open(os.path.join(ROOT, 'text', 'style_mercs.tsv'), encoding='utf-8'), delimiter='\t'))
    return {int(r['no']): r for r in rows}

def who_line(M, i):
    r = M[i]
    return '%s（%s、%s、一人称「%s」）口調: %s' % (r['nick_ja'], r['full_ja'], r['gender'], r['first_person'], r['tone'])

def main():
    os.makedirs(CH, exist_ok=True)
    for f in os.listdir(CH): os.remove(os.path.join(CH, f))
    M = mercs()
    edt = json.load(open(os.path.join(ROOT, 'work', 'edt.json'), encoding='utf-8'))
    by = {}
    for x in edt: by.setdefault(x['file'], []).append(x)
    chunks = []
    def unit(x, who, note=''):
        en = x['en']
        if SKIP.match(en): return None
        return dict(id='%s#%d#%s' % (x['file'], x['rec'], x['field']), en=en, who=who, note=note, max=(x['len'] - 1) // 2)
    # 傭兵（面談・任務中・事務所）: 2 人ずつ
    per = {'AIMQUOTE.EDT': (14, '面談（A.I.M. のビデオ面談で雇い主に返事）'),
           'DAYQUOTE.EDT': (33, '任務中（戦場での報告・独り言）'),
           'PSTQUOTE.EDT': (15, '事務所（契約の終わり・辞めるとき・給料）')}
    cur = []
    for i in range(64):
        for f, (n, note) in per.items():
            for x in by[f]:
                if x['rec'] // n == i:
                    u = unit(x, who_line(M, i), note)
                    if u: cur.append(u)
        if i % 2 == 1 or i == 63:
            chunks.append(cur); cur = []
    # 物語の人物
    JACK = 'ジャック・リチャーズ（雇い主。年配の科学者。プレイヤーに一日の評価・指示を伝える）'
    BRENDA = 'ブレンダ（ジャックの娘。研究者。丁寧語）'
    def file_units(f, who, note=''):
        return [u for u in (unit(x, who, note) for x in by[f]) if u]
    jac = file_units('JACQUOTE.EDT', JACK, '一日の終わりの報告・評価')
    chunks += [jac[:100], jac[100:]]
    chunks.append(file_units('QSTQUOTE.EDT', JACK, '朝の指示・事件の知らせ（話し手は主にジャック）'))
    chunks.append(file_units('INTQUOTE.EDT', 'オープニングの映像の字幕（ジャック、ブレンダ、ルーカス、部下などの会話。順番どおり）', '字幕')
                  + file_units('BREQUOTE.EDT', BRENDA, '続き番号の 2 件は 1 つの話の前半・後半')
                  + file_units('SANQUOTE.EDT', 'ルーカス・サンティーノ（敵の親玉）'))
    chunks.append(file_units('NATQUOTE.EDT', '島民の案内人（片言の英語→片言の日本語）', 'セクターごとの案内')
                  + file_units('SIGQUOTE.EDT', '看板の文字', '看板。大文字の英語→簡潔な日本語。暗号のような意味のない文字列は英語のまま'))
    chunks.append(file_units('WALQUOTE.EDT', '盗聴した無線（敵兵の会話・物音の説明）', ''))
    inv = file_units('INVQUOTE.EDT', '品物の名前（name）と説明（desc）', 'name は品物名、desc は説明文。手書きのメモ・暗号文は意味のない文字列ならそのまま')
    chunks += [inv[:136], inv[136:]]
    chunks.append(file_units('BIOQUOTE.EDT', 'A.I.M. の傭兵紹介文（だ・である調の紹介文）', '人名は style_mercs.tsv の表記'))
    # exe
    ex = json.load(open(os.path.join(ROOT, 'work', 'exe_units.json'), encoding='utf-8'))
    xs = []
    for x in ex:
        mx = 0 if x['kind'] == 'R' else x['slot'] // 2
        if x['mid']: mx = 10
        xs.append(dict(id='X:%05x' % x['off'], en=x['en'], who='画面の文字（ボタン・見出し・メッセージ）',
                       note='並び順に意味あり（前後の文から用途を推測）', max=mx))
    for k in range(0, len(xs), 110): chunks.append(xs[k:k + 110])
    for k, c in enumerate(chunks):
        json.dump(c, open(os.path.join(CH, 'c%03d.json' % k), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
    print(len(chunks), 'chunks', sum(len(c) for c in chunks), 'units')

if __name__ == '__main__':
    main()
