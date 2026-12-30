# 新しい OTRP 本体への移植手順（TID 連動盤）

この機能は、OTRP 本体には**呼び出し口（フック）を約 30 行入れるだけ**で、中身はすべて `interlocking/` にある。
新しい OTRP（例: v50 → v60）に載せ替えるときは、この手順に従う。

## 手順

```sh
# 0. 新しい OTRP のソースを用意する（このリポジトリの本体コードを新版に置き換える）

# 1. interlocking/ フォルダを丸ごとコピーする（変更不要のはず）

# 2. フックのパッチを当てる
git apply --3way interlocking/hooks.patch
#    当たらなかった箇所は、下の「フック一覧」を見て手で入れる

# 3. フックの入れ漏れと、使っている本体関数の有無を確認する
sh interlocking/check_hooks.sh

# 4. ビルドする（コンパイルエラー = 本体側の関数が変わった箇所。そこだけ追従する）
make -j4

# 5. 動作確認（下の「テスト」を参照）
python3 interlocking/tests/run_test.py --sim build/default/sim --workdir <作業ディレクトリ>

# 6. 新しいフックの差分でパッチを作り直す
git diff -- vehicle/simvehicle.cc simworld.cc simmenu.h simmenu.cc Makefile \
    cmake/SimutransSourceList.cmake Simutrans-Main.vcxitems > interlocking/hooks.patch
```

フックはすべて `#ifdef TID_INTERLOCKING` で囲み、`// TID_IL` の目印を付けてある。
`grep -rn "TID_IL" --include=*.cc --include=*.h --include=Makefile .` で全部見つかる。
`interlocking/interlocking.h` の `#define TID_INTERLOCKING 1` をコメントアウトすると、元の OTRP と同じ動作になる。

## グラフィック・動画の変更も一緒に移す

このブランチには【グラフィック】【動画】（[project/README.md](../project/README.md)）も入っている。こちらは `#ifdef` で切り分けず、
描画・入力・起動・設定画面に直接書き足してある（`display/visual_fx.*` `display/film*` `display/simgraph16.cc` `display/simview.cc`
`boden/grund.cc` `obj/simobj.*` `siminteraction.cc` `simmain.cc` `gui/display_settings.*` など。一覧は [project/graphics.md](../project/graphics.md)）。

- OTRP を更新するときは、上の「手順」のように本体を置き換えるのではなく、**新しい OTRP のタグをこのブランチにマージする**
  （例: `git merge otrp-v64_3_1`）。グラフィック・動画・連動盤の変更がまとめて残り、ぶつかった所だけ直せばよい。
- 手順 6 の `hooks.patch` は連動盤のフックだけにする。`Makefile` などグラフィック・動画の変更も入るファイルは、
  `TID_IL` の目印の部分だけを残す。
- 移したら、全テスト（`interlocking/tests/run_all.sh`）に加えて、ゲームを起動して画面設定の効果と「動画を撮る」を目で確かめる。
- 記録は [project/CHANGELOG.md](../project/CHANGELOG.md) の「統合の記録」にも書く。

## フック一覧

行番号は版によってずれるので、**関数名と目印のコード**で場所を示す。
v60 で関数が分割・改名されていたら、「役割」に合う場所を探して入れる。

### H1 信号判定 — `vehicle/simvehicle.cc`

- 役割: てこ扱い信号なら、信号を進行にするかどうかの判定を連動装置に任せる。
- 場所: `rail_vehicle_t::is_signal_clear()` の中。`cnv->clear_reserved_tiles();` を呼ぶ `if` ブロックの**直後**、
  信号の種類ごとの分岐（`is_simple_signal()` など）の**前**。
- ファイル先頭の `#include "simvehicle.h"` の後に `#include "../interlocking/interlocking.h" // TID_IL`。

```cpp
#ifdef TID_INTERLOCKING // TID_IL H1: signal controlled by the interlocking panel
	{ bool il_result; if(  interlocking_hook_signal( this, next_block, restart_speed, call_by_step, il_result )  ) { return il_result; } }
#endif
```

### H8 発車 — `vehicle/simvehicle.cc`

- 役割: 仮想出発信号（ホームに信号を置かない番線の出発管理）。発車しようとする列車を、出発進路が引かれるまでホームで待たせる。
- 場所: `rail_vehicle_t::can_enter_tile()` の中、`CAN_START` の分岐で、同じタイルの他の車両を調べるループの**後**、
  `if (!(w->has_signal()  ||  gr_current->get_crossing()))` の**前**。

```cpp
#ifdef TID_INTERLOCKING // TID_IL H8: virtual departure signal of the interlocking panel
				{ bool il_result; if(  interlocking_hook_departure( this, restart_speed, il_result )  ) { return il_result; } }
#endif
```

### H9 取得関数（到着予測用） — `simconvoi.h` / `vehicle/simvehicle.h`

- 役割: 「全区間在線」の到着予測（`il_query.cc` の `panel_ticks_until_arrival()`）が、本体の非公開の値を読むため。
  計算そのものは `interlocking/` にあり、本体は値を返す1行だけ。`#ifdef` は付けていない（読むだけで害がないため）。
- `simconvoi.h`: `is_in_delay_recovery()` の後に
  `uint8 get_speed_magnification() const { return speed_magnification; } // TID_IL H9: arrival forecast of the interlocking panel`
- `vehicle/simvehicle.h`: `vehicle_base_t` の `get_steps_next()`（本家にもともとある）の行末に `// TID_IL H9` の目印を付けただけ。
  本家がこの関数を消したら、同じ1行を足す。

### H2 ステップ処理 — `simworld.cc`

- 役割: 列車が通過した進路を自動で解除する（全クライアントで同じ順に実行される場所であること）。
- 場所: `karte_t::step()` の先頭。

```cpp
#ifdef TID_INTERLOCKING // TID_IL H2
	interlocking_hook_step();
#endif
```

### H3 セーブ／ロード — `simworld.cc`

- 役割: 連動装置の定義と状態をセーブデータに入れる。
- 保存: `karte_t::save(loadsave_t *file, ...)` の中、`// save all open windows` の
  `file->rdwr_byte( active_player_nr );` の**直前**（motd の後）。

```cpp
#ifdef TID_INTERLOCKING // TID_IL H3
	interlocking_hook_save( file );
#endif
```

- 読み込み: `karte_t::load(loadsave_t *file)` の中、`if( env_t::restore_UI )` で
  `active_player_nr` とウィンドウ情報を読むブロックの**直前**（motd の後）。保存と同じ位置になること。

```cpp
#ifdef TID_INTERLOCKING // TID_IL H3
	interlocking_hook_load( file );
#endif
```

- 読み込み完了: 同じ関数の `file->set_buffered(false);` の**直後**。

```cpp
#ifdef TID_INTERLOCKING // TID_IL H3
	interlocking_hook_load_finished();
#endif
```

- 注意: 連動装置のデータは「マーカー 1 バイト（0xA5）＋本体」の形で書く。古いセーブではその位置が
  プレイヤー番号（0〜15）なので区別できる。**OTRP 側でセーブ末尾の構成（motd → プレイヤー番号 → ウィンドウ）が
  変わっていたら、ここは要確認**。

### H4 マップ回転・破棄 — `simworld.cc`

- 回転: `karte_t::rotate90()` の中、`script_api::rotate90();` の後。引数は回転後の `cached_size.x`。

```cpp
#ifdef TID_INTERLOCKING // TID_IL H4
	interlocking_hook_rotate90( cached_size.x );
#endif
```

- 破棄: `karte_t::destroy()` の最後、`"world destroyed"` のメッセージの直前。

```cpp
#ifdef TID_INTERLOCKING // TID_IL H4
	interlocking_hook_reset();
#endif
```

### H5 メインループ — `simworld.cc`

- 役割: 外部の盤との通信（ローカルだけの処理。ゲーム状態は変えない）。
- 場所: `karte_t::interactive()` のループ内、`eventmanager->check_events();` の直後。

```cpp
#ifdef TID_INTERLOCKING // TID_IL H5
		interlocking_hook_interactive();
#endif
```

- `simworld.cc` の include 群（`#include "player/ai_scripted.h"` の後など）に
  `#include "interlocking/interlocking.h" // TID_IL`。

### H6 ツール登録 — `simmenu.h` / `simmenu.cc`

- 役割: 盤からの操作をネットワーク同期するためのツール `TOOL_INTERLOCKING`。
- `simmenu.h`: simple tool の enum の**最後**（`SIMPLE_TOOL_COUNT` の直前）に `TOOL_INTERLOCKING, // TID_IL H6`。
- `simmenu.cc`:
  - include に `#include "interlocking/il_tool.h" // TID_IL`
  - `CASE_TO_STRING(TOOL_INTERLOCKING); // TID_IL H6`（ツール名の一覧）
  - `create_simple_tool()` の `switch` に `case TOOL_INTERLOCKING: tool = new tool_interlocking_t(); break; // TID_IL H6`

### H7 ビルド設定

- `Makefile`: `SOURCES += simworld.cc` の後に `interlocking/il_bridge.cc` `il_hooks.cc` `il_manager.cc` `il_query.cc` `il_tool.cc`。
- `cmake/SimutransSourceList.cmake`: `simworld.cc` の後に同じ 5 ファイル。
- `Simutrans-Main.vcxitems`: `simworld.cc` の `ClCompile` の後に同じ 5 ファイル。

## 移植の記録

### v64.1.1 → v64.3.1（2026-12-30）

- このときはもう【グラフィック】【動画】も同じブランチに入っていたので、上の「グラフィック・動画の変更も一緒に移す」のとおり、
  本家のタグをマージした: `git fetch https://github.com/teamhimeh/simutrans.git tag v64_3_1` → `git tag otrp-v64_3_1 FETCH_HEAD` → `git merge otrp-v64_3_1`
  （v64.2 系も含めて本家 36 コミット）
- 衝突は 2 か所。`network/mcp_tools.cc`（本家が MCP ツール estimate_build_cost・list_addons・check_electrification を足した所が、
  【動画】の plan_film・get_film_facts・record_film と同じ場所）は両方を残した。`CLAUDE.md`（本家は `@AGENTS.md` の 1 行）は
  こちらの決まりを残し、本家の AGENTS.md を指す 1 行を足した。
- フック H1〜H9 はすべて元の場所に残った（`check_hooks.sh`）。本家の変更のうち連動盤に関係しそうなもの:
  三方向のマスの予約（#851、`rail_vehicle_t::can_enter_tile`）、短い番線の警告（#845）。全テストで確認する。
- 全テスト: 34 本すべて通った（一度で）。Windows 版のビルドも通った（実機・Wine での起動確認はしていない）。

### v62.4.2 → v64.1.1（2026-12）

- 方法: `git fetch --no-tags https://github.com/teamhimeh/simutrans refs/tags/v64_1_1:refs/tags/otrp-v64_1_1` → `git merge otrp-v64_1_1`
  （間の v62.5〜v62.5.2、v63〜v63.5、v64、v64.1 は v64.1.1 に含まれるので、まとめて 1 回で取り込んだ。本家 81 コミット）
- 衝突: 本家が simple tool の最後に `TOOL_SWITCH_PREV_PLAYER` を足した（simmenu.h / simmenu.cc）。本家のツールを先に、
  `TOOL_INTERLOCKING` を最後にして解決。フック H1〜H9 はすべて元の場所に残った。
- 本家の変更のうち連動盤に関係しそうなもの: 選択信号の停止位置（#801・#805。連動盤の信号の判断は選択信号の処理を参考にしている）、
  同じ番線に複数の編成（#767）、連結の不具合修正（#797・#804）、予約なしで走るときの信号の確認（#796）。全テストで確認する。
- 全テスト: 33 本のうち panel_test だけが 1 回失敗（「信号てこをまとめる」）。本家の変更ではなく盤の不具合だった：
  左右の信号を選んでから「まとめる」を押すまでに設定欄が描き直されると、選んだ信号が最初の候補に戻る。直した（relay.js）。
- Wine での確認はできなかった: この環境の Wine 9.0（Ubuntu の wine64）は、環境の準備（wineboot）の段階で
  `free(): invalid pointer` で落ちる（ASLR を止めても同じ）。Windows 版は Linux 版と同じソースで、全テストは Linux 版で確認。
- 作業環境を作り直した（クラウドのコンテナが新しくなり、ビルドの設定・MinGW・テスト用の作業フォルダが消えていたため）。
  手順は下の「作業環境を作り直す」。

### プルリクエスト nain76/TID_simutrans#1 の取り込み（2026-10）

- 全区間在線・OuDiaSecond 連携・遅延推定・駅名エイリアス・中継点付き進路・登録進路の優先を取り込んだ。
- 本体の改造を減らした: PR では到着予測の計算（約60行）が `simconvoi.cc` に入っていたのを `interlocking/il_query.cc` へ移し、
  本体は取得関数（H9）だけにした。移す前後の値が同じことを走行中の列車で確かめた。
- 機能の重なり: PR の「中継点」とこちらの「経由ボタン」は同じ機能なので 1 つ（経由）にまとめた。
- セーブ形式: PR のエイリアス・ダイヤは version 17・18 だったが、こちらの 17（カスタム盤の送信途中）と重なるため 18・19 に付け替えた。

### v62.4.1 → v62.4.2（2026-10）

- `git fetch https://github.com/teamhimeh/simutrans refs/tags/v62_4_2:refs/tags/otrp-v62_4_2` → `git merge otrp-v62_4_2`
- 本家の変更は表示設定を開くと落ちる不具合の修正だけ（#784）。衝突なし。
- 全テスト（Python 17 本・ブラウザ 4 本）が通ることを確認。このときブラウザのテストで、カスタム盤の編集を終えた後に
  編集用のマウス処理が残ってページのエラーが出ていたのを直した（本家の変更とは無関係、連動盤側の不具合）。
  ブラウザのテストは、ページのスクリプトのエラーが出たら不合格になるようにした。

### v62.3 → v62.4.1（2026-10）

- 方法: `git fetch https://github.com/teamhimeh/simutrans refs/tags/v62_4_1:refs/tags/otrp-v62_4_1` → `git merge otrp-v62_4_1`
- 衝突なし。`TOOL_INTERLOCKING` は最後の simple tool のまま。フックの位置もそのまま。
- 本家の変更のうち連動盤に関係しそうなもの: 連結の子列車の扱いの修正（#778）、停車位置の長さの計算（#777）。連結のテストで確認する。
- Windows 版のビルド: v62.3 のときと同じく `simres.o` を手で作ってから `make CFG=win64`。

### v62.0.3 → v62.3（2026-10）

- 方法: 本家のタグ `v62_3` をマージ。
  `git fetch https://github.com/teamhimeh/simutrans refs/tags/v62_3:refs/tags/otrp-v62_3` → `git merge otrp-v62_3`
- 衝突: H6 の 2 か所（`simmenu.h` のツール番号、`simmenu.cc` のツール生成）だけ。本家が `TOOL_EXPORT_MINIMAP`・
  `TOOL_HALT_PERMISSION` を足したので、`TOOL_INTERLOCKING` はその**後ろ**（最後の simple tool）に置いた。
  本家のツール番号（`menuconf.tab` が使う）は本家と同じまま。
- セーブ形式: `OTRP_VERSION_MAJOR` は 62 のまま（本家の v62.0.3 と v62.3 のセーブは互いに読める）。連動盤のデータは変更なし。
- Windows 版のビルド: `simres.rc` が作り直しになったとき、この環境の windres は `--preprocessor "<コマンド 引数…>"` の形を
  受け付けなかった（本体の `common.mk` の書き方）。本体は変えず、次のように手で作ってから `make CFG=win64` した:
  `x86_64-w64-mingw32-windres --preprocessor=x86_64-w64-mingw32-g++ --preprocessor-arg=-E --preprocessor-arg=-xc --preprocessor-arg=-DRC_INVOKED -DREVISION=0 -O COFF simres.rc build/win64/simres.o`
- `interlocking/` 側の変更: なし。全テスト（Python 17 本・ブラウザ 3 本）が通ることを確認。

### v50.2 → v62.0.3（2026-10）

- 方法: 本家のタグ `v62_0_3` をこのブランチにマージ（このリポジトリの main は本家の履歴の途中なので、共通の祖先がある）。
  `git fetch https://github.com/teamhimeh/simutrans refs/tags/v62_0_3:refs/tags/otrp-v62_0_3` → `git merge otrp-v62_0_3`
- 衝突: H6（ツール番号・ツール名・ツール生成）と H4（`destroy()`）の 3 か所だけ。本家の追加分の**後ろ**にフックを置いて解消。
- 本体の変更で `interlocking/` 側を直したところ:
  - v51 以降、経路探索は `step` の中でしか行えない（`sync_step` から呼ぶと共有の探索用配列を壊す）。
    選択信号と同じく、`sync_step` からの呼び出しでは `cnv->request_signal_check_in_step()` を呼んで停止し、
    step での再確認（`call_by_step == true`）のときに経路を作るようにした（`il_manager.cc` の `on_signal()`）。
  - テストの時刻表の文字列（`TOOL_CHANGE_CONVOI` の `g`）は、各停車駅の項目が 12 個 → 14 個に増えた。
- 確認したが変更不要だったところ:
  - セーブの末尾: 読み込み側に本家 124 系向けのブロック（チャット・速度記録）が増えたが、OTRP は 122 形式で保存するので
    そのブロックは通らない。保存側（motd の直後）と読み込み側のフックの位置は一致している。
  - 経路の置き換え（`remove_koord_from()` → `append()`）は v62 の選択信号も同じ方法。コーナー情報は座標から計算される。

## `interlocking/` から使っている本体の関数

v60 でこれらの名前や引数が変わっていたら、`interlocking/` 側を直す（`check_hooks.sh` でも確認する）。

| 関数 | 使っている場所 |
|---|---|
| `rail_vehicle_t::block_reserver()` | `il_manager.cc` の `on_signal()` |
| `convoi_t::access_route()` / `get_route()` / `get_coupling_convoi()` / `set_next_stop_index()` | 同上（経路の置き換え） |
| `route_t::calc_route()` / `remove_koord_from()` / `append()` | 同上 |
| `schiene_t::is_reserved()` / `get_reserved_convoi()` | 進路の設定判定・自動解除 |
| `grund_t::get_neighbour()` / `weg_t::get_ribi()` | 進路の探索 |
| `haltestelle_t::get_halt()` / `get_alle_haltestellen()` / `get_tiles()` | 着点が番線かどうかの判定、盤の駅一覧（`il_query.cc`） |
| `planquadrat_t::get_boden_bei()` / `grund_t::get_halt()` / `has_depot()` | 盤の配線略図（`il_query.cc`） |
| `signal_t::set_state()` / `get_state()` | 信号の現示 |
| `tool_t::simple_tool[]` / `karte_t::set_tool()` | ブリッジからのコマンド実行 |

**選択信号の経路置き換え処理（`rail_vehicle_t::is_choose_signal_clear()`）を参考に、同等の処理を
`il_manager.cc` の `on_signal()` に書いている。** OTRP 側でこの処理が変わっていたら、こちらにも反映するか確認する。

## テスト

自動テストはヘッドレス版のゲームを起動して使う。

- `run_test.py`（Python）: 連動装置の動作（行単位プロトコル）。シナリオ il-test
- `panel_test.mjs`（Node.js + Playwright）: Web 盤を実際のブラウザで操作する。シナリオ il-test
- `pass_test.py`: 通過列車。`tandem_test.py [--relay] [--lever G|P]`: 縦列停車。`panel_tandem_test.mjs`: 盤の「手前」の着点。
  この 3 つはシナリオ il-tandem（作業ディレクトリの `pak64/scenario/il-tandem` を `interlocking/tests/il-tandem` へのリンクにする）
- `coupling_test.py [--relay] [--save | --auto]`: 留置線でピンクのてこで連結させ、連結したまま出発させる。
  `--save` はピンクの進路を引いてからセーブ・ロード、`--auto` は自動モード。シナリオ il-coupling（S1・S2 が選択信号。リンクは同様）
- `panel_custom_test.mjs`: カスタム盤（下書き、保存、運転、編集、継電）。シナリオ il-tandem
- `marks_test.py`: マグネット・メモ（使用停止で進路・てこ・ポイントを止める、回転、セーブ）。シナリオ il-tandem
- `rescan_test.py`: 配線を読み直す（番線を短くする・線路を外す・信号を撤去する）。シナリオ il-tandem。
  ゲームの一般ツール（撤去など）は、テスト用の `debug_work <ツール番号> x,y,z`（`TID_IL_DEBUG` のときだけ）で使う
- `coupling_more_test.py --case mid|depart [--relay]`: mid＝途中駅で切り離し、残った列車が出発点の手前から出る（y=12 の線）。
  depart＝番線の出発点のピンクのてこで、子編成が番線から連結しに行く
- `coupling_platform_test.py [--relay]`: 番線で連結、終端駅で切り離し、それぞれ出発の進路で出す。シナリオ il-coupling
- `child_process_test.cc`（C++、【動画】）: 動画撮影が ffmpeg などを呼ぶ所（`sys/child_process.cc`）。引数がそのまま届く、ゲームのソケットを渡さない、ない命令はエラー、kill で止まる

選択信号の処理のほか、**`convoi_t` の到着（経路の終わりに着くと到着扱い）**と
**`rail_vehicle_t::block_reserver()` がマス単位で予約すること**を前提にしている（縦列停車・同じ駅の別番線への停車）。
OTRP 側でここが変わったら tandem_test.py で確認する。

連結は OTRP の `rail_vehicle_t::can_couple()`（public）と `convoi_t::can_start_coupling()` を使う。
`can_enter_tile()` は、連結相手が先の閉塞にいる子編成には、その手前の信号を確かめない（選択信号で「連結誘導」オンのときを除く）。
連動盤の信号で子編成を止めるには、その信号を選択信号＋連結誘導にする必要がある（coupling_test.py の前提）。

```sh
NODE_PATH=$(npm root -g) node interlocking/tests/panel_test.mjs build/default/sim <作業ディレクトリ> <スクリーンショットの保存先>
```

`interlocking/tests/run_test.py` が、ヘッドレス版のゲームを起動して外部の盤と同じ経路（TCP ブリッジ）で操作し、
次を確認する: てこ扱い信号で列車が止まる／敵対進路の拒否／扱者が選んだ番線を通る／通過後の自動解除／
マップ回転／セーブ・ロード。

```sh
# ヘッドレス版のビルド（config.default）
#   BACKEND = posix / COLOUR_DEPTH = 0 / OSTYPE = linux / MULTI_THREAD = 1
make -j4

# 作業ディレクトリ: simutrans/ の config, text, script, themes, font と pak64 を置き、
#   pak64/scenario/il-test を interlocking/tests/il-test へのリンク（またはコピー）にする
python3 interlocking/tests/run_test.py --sim build/default/sim --workdir <作業ディレクトリ>
```

## 作業環境を作り直す（新しいコンテナで）

```sh
# 1. ヘッドレス版（テスト用）。config.* はリポジトリに入れない
printf 'BACKEND = posix\nCOLOUR_DEPTH = 0\nOSTYPE = linux\nMULTI_THREAD = 1\nDEBUG = 1\nOPTIMISE = 0\nWITH_REVISION = 0\n' > config.default
make -j$(nproc)

# 2. テスト用の作業フォルダ <wd>: simutrans/ の config text script themes font と pak64
#    pak64 は https://downloads.sourceforge.net/project/simutrans/pak64/124-0/simupak64-124-0.zip
#    （zip の中の simutrans/pak を <wd>/pak64 として置く）
#    テスト用シナリオは interlocking/tests/il-* へのリンクにする
for sc in il-test il-tandem il-coupling il-via; do ln -sfn "$PWD/interlocking/tests/$sc" <wd>/pak64/scenario/$sc; done

# 3. 全テスト（一部だけで済ませない）。ログは <wd>/test_logs に入る
bash interlocking/tests/run_all.sh <wd> [スクリーンショットの保存先]

# 4. Windows 版: MinGW（g++-mingw-w64-x86-64-posix）と cmake を入れてから
sh interlocking/tools/build_windows.sh <作業フォルダ>
```

## AI に移植を頼む場合の依頼文テンプレート

```
OTRP 本体を vXX に更新し、TID 連動盤（interlocking/）を載せ直してください。
手順は interlocking/PORTING.md に従ってください。
- interlocking/ はそのまま使い、本体には hooks.patch のフック（// TID_IL）だけを入れること
- パッチが当たらない箇所は、PORTING.md の「フック一覧」の役割と場所の説明から入れる場所を判断すること
- check_hooks.sh とビルドが通ることを確認し、run_test.py の結果を報告すること
- 本体の既存コードのロジックは変更しないこと
```
