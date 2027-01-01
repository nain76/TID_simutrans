# TID_simutrans プロジェクトの案内

Simutrans OTRP（v64.3.1 ベース）に、自分たちで作った機能を足したものです。
このフォルダ（`project/`）には、**機能ごとの説明・変更の記録・改善の頼み方**をまとめます。
新しく作業を始めるときや、改善を頼むときは、まずこのページを見てください。

| ファイル | 内容 |
|---|---|
| [README.md](README.md)（このページ） | 機能の一覧、それぞれの場所と説明書 |
| [CHANGELOG.md](CHANGELOG.md) | 機能ごとの変更の記録（いつ・何を・どのコミットで） |
| [REQUESTS.md](REQUESTS.md) | 改善の頼み方と、機能ごとの残っている課題 |
| [graphics.md](graphics.md) | グラフィック機能の説明 |
| [../CLAUDE.md](../CLAUDE.md) | AI（Claude）が作業するときの決まり |

## 機能の一覧（主軸 4 本＋予定 1 本）

改善を頼むときや記録には、下の **呼び名**（【】の中）を使います。

| 呼び名 | 何をするか | コードの場所 | 説明書 | 状態 |
|---|---|---|---|---|
| 【連動盤】信号制御盤 | 駅の信号と進路をブラウザの盤で扱う。電子連動盤（着点ボタン）、継電てこ盤、カスタム盤、マグネット・メモ、接近表示、経由、両方向信号 | `interlocking/`（`panel/` の `core.js` `operate.js` `render.js` `actions.js` `relay.js` `custom.js` `marks.js`） | [interlocking/README.md](../interlocking/README.md)、[PROTOCOL.md](../interlocking/PROTOCOL.md) | 使える |
| 【TID】全区間在線・路線盤 | 路線全体の在線を見る。全区間在線の地図、TID 風の路線盤（区間在線・列番・遅れ・折り返し・手での付け直し・色分け）、OuDiaSecond のダイヤ連携、駅名エイリアス、会社ごとの表示 | `interlocking/`（`panel/traffic.js` `panel/line.js`、`il_query.cc` の全区間在線） | [interlocking/README.md](../interlocking/README.md) の「路線盤」「接続区間の在線」 | 使える |
| 【グラフィック】見た目の効果 | 時間帯の光、影、水のきらめき、夜の灯り、雲の影、朝もや、季節の粒、映り込み、光の筋、雨、車両と街灯の明かり、花火、絵の雰囲気、写真モード | `display/visual_fx.*`、`gui/display_settings.*`、`gui/photo_mode.*` | [graphics.md](graphics.md) | 使える |
| 【動画】動画撮影 | ゲームが自分でカメラを動かして動画を撮る。台本、AI に台本を書かせる、実況のセリフと字幕 | `display/film.*`、`display/film_plan.*`、`gui/film_frame.*`、`sys/child_process.*`、`simutrans/film_helper.ps1` | [documentation/film.md](../documentation/film.md) | 使える |
| 【AI構築】ゲーム内構築システム | AI がゲームの中で街・駅・線路を造る | まだ入っていない（別のセッションで作業中） | — | 予定 |

ビルド・テスト・OTRP の更新・統合のように、機能をまたぐものは **【共通】** と呼びます。

### 機能どうしの関係

- 4 つとも同じ exe に入ります。ゲームのセーブの形式に手を入れるのは【連動盤】【TID】だけです（連動盤のデータとして保存）。
- 【グラフィック】【動画】はゲームの状態を変えないので、セーブにもネットワークゲームの同期にも影響しません。設定はユーザーフォルダの別ファイルに入ります。
- 【動画】は【グラフィック】の設定（時間帯・天気・花火・写真の雰囲気）を使って場面を撮ります。
- 本体（OTRP）への手の入れ方
  - 【連動盤】【TID】: `#ifdef TID_INTERLOCKING` の差し込み 8 か所と取得関数（[interlocking/PORTING.md](../interlocking/PORTING.md) の H1〜H9）。
  - 【グラフィック】【動画】: 描画（`display/simgraph16.cc` `display/simview.cc` `boden/grund.cc` `obj/simobj.cc`）、入力（`siminteraction.cc`）、起動（`simmain.cc`）、設定画面などに直接書き足し。OTRP を更新するときは、この 2 つの変更も移します（[CHANGELOG.md](CHANGELOG.md) の「統合の記録」参照）。

## ブランチと出どころ

| 場所 | 内容 |
|---|---|
| `nain76/TID_simutrans` の `claude/laughing-curie-1apqbj` | **主軸 4 本をまとめた開発ブランチ**（ここで作業する） |
| `nain76/simutrans-otrp-visual` の `main` | 【グラフィック】【動画】を作っていた元のリポジトリ。2026-12-29 のコミット `34c0b859a` までをこのブランチに統合済み |
| `nain76/TID_simutrans` の `claude/visual-effects` | 別のセッションが作ったブランチ。中身は OTRP v64.1.1 のままで、独自の変更はない |

## ビルドと配布

- Linux（テスト用）: `make`（設定は `config.default`）。作り直す手順は [interlocking/PORTING.md](../interlocking/PORTING.md) の「作業環境を作り直す」。
- Windows 64bit: `interlocking/tools/build_windows.sh <作業フォルダ>`（MinGW でクロスビルド）。
- ランチャーで配る物は `interlocking/tools/make_launcher_zip.sh <出力先>` で作る（exe・`interlocking_panel`・ゲームの共通スクリプト `script/`・訳を足した `text/ja.tab`・`en.tab`。`film_helper.ps1`・`il_cli.py` は入れない）。管理者がサーバーの Simutrans のフォルダに上書きで展開して公開し直す。
- ランチャーで配る場合: ランチャーは exe・ゲームのデータ・`interlocking_panel` を配るが、スクリプト（`film_helper.ps1`・`il_cli.py`）と ffmpeg.exe は配らない決まり。これらは `interlocking/tools/make_extras.sh <出力先>` で作る zip を使う人に渡す。追加の訳は、サーバー側で `ja_tsuiki.bat` を実行して `text/ja.tab` に足し、本体を公開し直せばランチャーで届く（友人の PC で足しても、同期で元に戻る）。
- Simutrans を入れていない人に渡すときは、`interlocking/tools/make_portable.sh <出力先>` で「すぐに遊べるセット」を作ります（exe・`simutrans/` のゲームのデータ・pak64・盤・説明 `README_TID.txt`。説明の元は `interlocking/tools/portable_README.txt`）。
- 配布する zip（`interlocking/tools/make_zip.sh` で作る）には、exe・`interlocking_panel` フォルダ（`interlocking/panel/` のコピー）・ゲームの共通スクリプト `script/`（古いままだとスクリプトツールが選べない）・`il_cli.py`・`film_helper.ps1`・説明書と、追加の訳を足す道具 `ja_tsuiki/`（`ja_tsuiki.bat`・`.ps1`・`.txt`。`interlocking/tools/make_tsuiki.sh` で作る）を入れます。利用者が `ja_tsuiki.bat` をダブルクリックすると、このブランチで足した文だけを `text\ja.tab` の最後に足します（目印の行で囲むので何度実行しても二重にならない。控えを作る。最後の空の行も消す）。別の方法として、`tab_additions.py` で作る `ja_tid.tab` を pak の `text/` フォルダに置いても読まれます（`simutrans/text/` に置くと言語の 1 つとして読まれてしまうので置かない）。リポジトリの `simutrans/text/ja.tab` は OTRP の文しか入っていないので、ゲームの ja.tab を置き換える用には配りません。OTRP を更新したら、`make_zip.sh` の `OTRP_TAG` も新しいタグにします。【動画】で mp4 を作るには、利用者が `ffmpeg.exe` を exe と同じフォルダに置きます。

## サーバーの運用

- ネットワークゲームの一時停止（Nettool の `pause` `resume`）: [server.md](server.md)

## テスト

全部まとめて流します（一部だけで済ませない）。内容は [interlocking/PORTING.md](../interlocking/PORTING.md) の「テスト」。
【グラフィック】【動画】には自動テストがまだ少なく、Windows 用の `.github/test-film-helper.ps1` と、ゲームを起動して画面を確かめる方法が中心です。
