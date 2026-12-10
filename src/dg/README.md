# ジャグド・アライアンス デッドリーゲーム 日本語化 ソース

GOG 版 Jagged Alliance: Deadly Games 用の `winmm.dll`（ゲームのフォルダの `DOSBOX` に置くと、文を日本語に差し替えて描く）と、訳からデータを作る道具です。

- `dll/` … winmm.dll の本体。`tools/make_patch.py` で作った `build/patch.bin`（字の形、訳、絵の差分）を埋め込み、`build.bat`（Visual Studio の x86 の cl）で組み立てます。`build.bat test` は試験用の仕組み（`JAJP_TEST`）を入れた版を作ります（配布しません）
  - `jajp.c` … ファイルの読み込みを横取りして、訳を入れたプログラムと文のファイルを組み立てる。文字列を描く関数を置き換える
  - `hires.inc` … DOSBox の拡大後の画面に、東雲フォント 12 ドットで日本語を描き直す（裏の画面に描いてから表に写す）
  - `dat.inc` … 絵の書庫（DAT）の中の PCX に差分を当てて組み直す
- `tools/extract.py` / `tools/edt.py` / `tools/exe_units.py` / `tools/cpn.py` … 英文を抜き出す（`cpn.py` はキャンペーンとシナリオの文）
- `tools/chunk.py` / `tools/merge.py` … 訳の組を作る・訳をまとめて検査する
- `tools/imgjp.py` … 絵の中の文字を消して日本語の印を置き、差分を作る
- `tools/make_patch.py` … 訳と字の形から `build/patch.bin` を作る
- `tools/le.py` / `tools/jdis.py` / `tools/jdis1.py` / `tools/xref.py` / `tools/jstr.py` / `tools/strscan.py` / `tools/sigmatch.py` … 実行ファイル（LE 形式）を読む・逆アセンブルする
- `tools/jadat.py` / `tools/lsdat.py` / `tools/grid.py` / `tools/labels.py` / `tools/autolabel.py` / `tools/inkof.py` / `tools/region.py` / `tools/annot.py` … 絵の書庫を読む・絵の中の字の場所を調べる
- `tools/win.py` / `tools/hicheck.py` / `tools/rawcount.py` / `tools/mkconf.py` / `tools/memscan.py` … 試験用（DOSBox の起動・画面の取り込み・確認）

必要なもの: Python 3（Pillow、numpy、capstone）、Visual Studio。
ゲーム本体（GOG 版）、訳のファイル（`text/`）、絵の中の字の指定（`tools/images_src.py`）、フォント（東雲フォント・美咲フォント・k8x12 の BDF、BIZ UDPゴシック、`font/` に置く）は各自で用意してください。
