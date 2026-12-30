# AI（Claude）が作業するときの決まり

このリポジトリは Simutrans OTRP に、次の機能を足したものです。まず [project/README.md](project/README.md) を読んでください。
OTRP 本体のソースの場所・ビルド・本家のテストの手引きは、本家の [AGENTS.md](AGENTS.md) にあります。

- 【連動盤】信号制御盤 — `interlocking/`
- 【TID】全区間在線・路線盤 — `interlocking/`（`panel/traffic.js` `panel/line.js`）
- 【グラフィック】見た目の効果 — `display/visual_fx.*` ほか（[project/graphics.md](project/graphics.md)）
- 【動画】動画撮影 — `display/film*` ほか（[documentation/film.md](documentation/film.md)）
- 【AI構築】ゲーム内構築システム — 予定

## 決まり

1. **どの機能の作業かをはっきりさせる。** 利用者の依頼がどの機能の話か分からないときは確かめる。コミットの説明の 1 行目は英語のまま、本文か 1 行目の頭で機能が分かるようにする。
2. **作業のたびに記録を残す。** 機能を足した・直したら、[project/CHANGELOG.md](project/CHANGELOG.md) のその機能の表に「日付・内容・コミット」を足す。課題が増えた・片付いたら [project/REQUESTS.md](project/REQUESTS.md) を直す。統合や OTRP の更新は「統合の記録」に書く。
3. **説明書を一緒に直す。** 使い方が変わったら、その機能の説明書（上のリンク、`interlocking/README.md`、`interlocking/PROTOCOL.md`）も同じコミットで直す。
4. **本体への手は小さく。** 【連動盤】【TID】は `#ifdef TID_INTERLOCKING` の差し込み（[interlocking/PORTING.md](interlocking/PORTING.md) の H1〜H9）だけを使う。差し込みを増やすときは PORTING.md と `interlocking/check_hooks.sh` も直す。
5. **テストは全部流す。** 一部だけで済ませない（手順は interlocking/PORTING.md の「テスト」）。
6. **利用者への説明は日本語で。** やさしい言葉で、どの機能の話かを最初に書く。
7. 開発ブランチは `claude/laughing-curie-1apqbj`。
