# 訳の単位を分ける → work/chunks/cNNN.json  [{id, en, who, note, max}]
#   id: EDT は "ファイル@位置"、exe は "X:va(16進)"。max は字数の上限（0 は上限なし）
import sys, os, json, re, csv
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
CH = os.path.join(ROOT, 'work', 'chunks')
LIMIT = 7000      # 1 束の英文の字数のめやす

NOTE = {
    'AIMBIOS': 'A.I.M. のサイトの傭兵紹介（0 欄は紹介文、1 欄は補足）。だ・である調',
    'MERCBIOS': 'M.E.R.C. のサイトの傭兵紹介。だ・である調',
    'AIMHIST': 'A.I.M. のサイトの沿革のページ', 'AIMPOL': 'A.I.M. のサイトの規約のページ（契約書らしい堅い文体）',
    'ALUMNAME': 'A.I.M. の元会員の名前（人名はカタカナ）', 'ALUMNI': 'A.I.M. の元会員の紹介文',
    'BRAYDESC': 'Bobby Ray\'s（銃砲店の通販サイト）の品物。0 欄は品名、1 欄は説明',
    'ITEMDESC': '品物の名前と説明。0 欄は品名（長め）、1 欄は短い品名（画面が狭いので 8 字前後）、2 欄は説明',
    'CREDITS': 'スタッフロール。@ で始まる制御部分（@T,C208,...; や @}; や @T,{; など）は英字のまま残し、その後ろの役職名だけ訳す。人名・会社名は英字のまま',
    'EMAIL': 'ゲーム内のメール（差出人ごとの文体で）', 'FILES': 'ゲーム内の資料ファイル（調査報告など）',
    'FLOWERCARD': '花屋で花に添えるカードの文例', 'FLOWERDESC': '花屋のサイトの花束の説明',
    'HELP': '操作の説明（画面ごとのヘルプ）', 'IMPASS': 'I.M.P.（性格診断サイト）の質問と選択肢',
    'IMPTEXT': 'I.M.P. のサイトの文と、診断結果の性格の説明', 'INSURANCEMULTI': '傭兵の生命保険会社のサイト',
    'INSURANCESINGLE': '傭兵の生命保険会社のサイト（短い見出し）', 'QUESTS': 'クエストの名前（短い見出し）',
    'RIS': 'R.I.S.（偵察情報サービス）の報告書',
}

def mercs():
    p = os.path.join(ROOT, 'text', 'style_mercs.tsv')
    rows = list(csv.DictReader(open(p, encoding='utf-8'), delimiter='\t'))
    return {int(r['no']): r for r in rows if r['no'].strip().isdigit()}

def who_merc(M, i, nick):
    r = M.get(i)
    if not r: return '%s（style.md の口調表に従う）' % nick
    return '%s（%s、%s、一人称「%s」）口調: %s' % (r['nick_ja'], r['full_ja'], r['gender'], r['first_person'], r['tone'])

def main():
    os.makedirs(CH, exist_ok=True)
    for f in os.listdir(CH): os.remove(os.path.join(CH, f))
    M = mercs()
    src = json.load(open(os.path.join(ROOT, 'text', 'src_edt.json'), encoding='utf-8'))
    groups = {}
    for x in src: groups.setdefault(x['grp'], []).append(x)
    chunks = []
    st = {'cur': [], 'n': 0}
    def flush():
        if st['cur']: chunks.append(st['cur'])
        st['cur'] = []; st['n'] = 0
    def push(units):
        tot = sum(len(u['en']) for u in units)
        if st['n'] and st['n'] + tot > LIMIT: flush()
        for u in units:
            if st['cur'] and st['n'] + len(u['en']) > LIMIT: flush()
            st['cur'].append(u); st['n'] += len(u['en'])
    def unit(x, who, note):
        return dict(id='%s@%d' % (x['file'], x['off']), en=x['en'], who=who, note=note, max=x['max'])
    # 傭兵（M）
    for g in sorted(k for k in groups if re.fullmatch(r'M\d{3}', k)):
        i = int(g[1:]); spk = groups[g][0]['spk']
        note = '傭兵・仲間の台詞（戦場での報告・独り言、雇われるとき・辞めるときなど）。並びは台詞の番号順'
        if 51 <= i <= 56: note = 'I.M.P. で作ったプレイヤー自身の分身の声。' + note
        push([unit(x, who_merc(M, i, spk), note) for x in groups[g]])
    # NPC（N, D）— 同じ人物の N と D を続けて
    for g in sorted((k for k in groups if re.fullmatch(r'[ND]\d{3}', k)), key=lambda k: (k[1:], k[0])):
        i = int(g[1:]); spk = groups[g][0]['spk']
        who = who_merc(M, i, spk) if i in M else '%s（人物番号 %d。style.md の口調表に従う）' % (spk, i)
        note = 'NPC との会話' + ('（D: 別の場面の台詞。style.md を参照）' if g[0] == 'D' else '')
        push([unit(x, who, note) for x in groups[g]])
    # 市民
    civ = []
    for g in sorted(k for k in groups if k.startswith('CIV') or re.fullmatch(r'S[A-P]\d+', k)):
        civ += [unit(x, '町の市民（' + g + '）', '市民が話しかけられたときの一言。町や状況ごとの台詞') for x in groups[g]]
    push(civ)
    # サイト・説明
    for g in sorted(NOTE):
        push([unit(x, '文章', NOTE[g]) for x in groups.get(g, [])])
    flush()
    # 画面の文字
    ex = json.load(open(os.path.join(ROOT, 'work', 'exe_units.json'), encoding='utf-8'))
    xs = [dict(id='X:%06x' % u['va'], en=u['en'], who='画面の文字（ボタン・見出し・メッセージ）',
               note='並び順に意味あり（前後の文から用途を推測）', max=u['max']) for u in ex]
    for k in range(0, len(xs), 140): chunks.append(xs[k:k + 140])
    for k, c in enumerate(chunks):
        json.dump(c, open(os.path.join(CH, 'c%03d.json' % k), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
    print(len(chunks), 'chunks', sum(len(c) for c in chunks), 'units', sum(len(u['en']) for c in chunks for u in c), 'chars')

if __name__ == '__main__':
    main()
