# ジャグド・アライアンス シリーズ 日本語化プロジェクト

ジャグド・アライアンス（Jagged Alliance）シリーズを日本語で遊べるようにする、非公式のファンメイド日本語化プロジェクトです。
GOG.com で販売されている版を対象に、第1作から順に日本語化していきます。
開発元・販売元とは関係ありません。

- サイト（作品の紹介・入れ方）: https://higesho.github.io/jagged-alliance-ja/
- ダウンロード: [リリース](https://github.com/higesho/jagged-alliance-ja/releases)
- 日本語化プロジェクトの一覧: https://higesho.github.io/ja/

## 作品一覧

| 作品 | 状態 | ダウンロード |
|---|---|---|
| ジャグド・アライアンス（Jagged Alliance） | 公開中 | [JaggedAlliance_JP.zip](https://github.com/higesho/jagged-alliance-ja/releases/tag/ja1-v1.2) |
| ジャグド・アライアンス デッドリーゲーム（Jagged Alliance: Deadly Games） | 公開中 | [JaggedAllianceDG_JP.zip](https://github.com/higesho/jagged-alliance-ja/releases/tag/dg-v1.1) |
| ジャグド・アライアンス2（Jagged Alliance 2） | 公開中 | [JaggedAlliance2_JP.zip](https://github.com/higesho/jagged-alliance-ja/releases/tag/ja2-v1.1) |

## 入れ方

1. zip（第1作は `JaggedAlliance_JP.zip`、デッドリーゲームは `JaggedAllianceDG_JP.zip`、第2作は `JaggedAlliance2_JP.zip`）の中身を、ゲームのフォルダ（`JA.EXE`・`DG.EXE`・`ja2.exe` があるフォルダ）にそのまま展開します。
2. 第1作とデッドリーゲームはゲームのフォルダの中の `DOSBOX` フォルダに、第2作はゲームのフォルダに `winmm.dll` が増えれば完了です。
3. いつもどおり GOG Galaxy やショートカットから起動します。

外すときは、増えた `winmm.dll` を消せば英語版に戻ります。
ゲームのファイルは書き換えません。配布物には原作のプログラムやデータは入っていません。

## ソース

`src/` に日本語化の DLL と道具のソースがあります（MIT ライセンス）。訳の表・原作のデータ・フォントは入っていません。

## ご意見・誤訳の報告

誤訳や不自然な訳に気づいたら、Issues で教えてください。

## クレジット・権利

- 東雲フォント: パブリックドメインのフォントです。
- 美咲フォント（Copyright (C) 2002-2021 Num Kadoma）、k8x12（Copyright (C) 2015-2021 Num Kadoma）: 自由に利用・複製・再配布できるフリーソフトウエアです。
- BIZ UDPゴシック: SIL Open Font License 1.1 のフォントです。
- Jagged Alliance・Jagged Alliance: Deadly Games・Jagged Alliance 2 のゲームの画像・文章の権利は原作の権利者にあります。
- `src/` の自作のプログラムは MIT ライセンスです（[LICENSE](LICENSE)）。
