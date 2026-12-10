# ジャグド・アライアンス2 日本語化 ソース

GOG 版 Jagged Alliance 2（1.12）用の `winmm.dll`（`ja2.exe` と同じフォルダに置くと、文を日本語に差し替えて描く）と、訳からデータを作る道具です。

- `dll/` … winmm.dll の本体。`tools/make_patch.py` で作った `build/patch.bin`（字の形、訳、名前、字幕、絵の差分）を埋め込み、`build.bat`（Visual Studio の x86 の cl）で組み立てます。`build.bat test` は試験用の仕組み（`JA2JP_TEST`）を入れた版を作ります（配布しません）
  - `proxy.c` … 本物の winmm.dll の関数をすべて取り次ぐ
  - `main.c` … ja2.exe の版を確かめて、各部を仕掛ける
  - `font.c` … ゲームのフォントに日本語の字を足す。枠に入らない文字列は細い字（k8x12）で描く
  - `text.c` … EDT の文と exe の文字列を訳に差し替える
  - `wrap.c` / `kinsoku.h` … 日本語の折り返しと行頭・行末の禁則
  - `names.c` … 傭兵や町の人の名前をカタカナで見せる（セーブの中は英語のまま）
  - `movie.c` … ムービー（Smacker）に字幕を描く
  - `img.c` … 絵（STI）の中の文字に差分を当てる
  - `testio.c` / `fakedd.c` … 試験用（入力の注入と画面の取り込み）
- `tools/extract.py` / `tools/edt.py` / `tools/exerefs.py` / `tools/exe_units.py` / `tools/wstr.py` … 英文を抜き出す
- `tools/chunk.py` / `tools/merge.py` / `tools/build_names.py` … 訳の組を作る・訳をまとめて検査する・名前の表を作る
- `tools/imgpatch.py` / `tools/sti.py` / `tools/sti_sheet.py` … 絵の中の文字を消して日本語を描き、差分を作る
- `tools/make_patch.py` … 訳と字の形から `build/patch.bin` を作る
- `tools/slf.py` / `tools/pe.py` / `tools/jdis.py` … 書庫（SLF）と実行ファイルを読む・逆アセンブルする
- `tools/win.py` / `tools/go_*.sh` … 試験用（ゲームの起動・操作・画面の取り込み）

必要なもの: Python 3（Pillow、capstone）、Visual Studio。
ゲーム本体（GOG 版）、訳のファイル（`text/`）、字幕、フォント（東雲フォント・美咲フォント・k8x12 の BDF、BIZ UDPゴシック、`font/` に置く）は各自で用意してください。
