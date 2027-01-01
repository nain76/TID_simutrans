# ネットワークゲームのサーバーを一時停止する【共通】

サーバーの管理者が、ネットワークゲームの時間を止められます。参加者（クライアント）は、サーバーが進めた所までしかゲームを進めないので、サーバーを止めると全員がその場で止まります。

## 使い方

このブランチで作った `Nettool.exe`（新しい版）を使います。サーバーも、このブランチの exe で動かします。

```
Nettool.exe -s 127.0.0.1:13353 -p 管理パスワード pause
Nettool.exe -s 127.0.0.1:13353 -p 管理パスワード resume
```

- `pause`: 一時停止します。全員のチャットに「Server: the game is paused. / サーバーが一時停止しました」と出ます。
- `resume`: 再開します。全員のチャットに「サーバーが再開しました」と出ます。
- ポート番号と管理パスワードは、いつもの `say` や `force-sync` と同じです。
- 古い Nettool.exe には `pause` `resume` がありません。古いサーバーの exe に送っても何も起きません。

## 止めている間のこと

| できること・起きること | 内容 |
|---|---|
| 画面 | 動きます。地図を動かす、ウィンドウを開く、チャットは使えます |
| 列車・時計 | 全員、同じ所で止まります。ずれません |
| 建設・連動盤の操作 | 受け付けますが、実際に起きるのは再開したときです（まとめて実行） |
| 新しく入る人 | 読み込みの画面で待ち、再開した直後に参加が終わります。参加しても勝手に再開しません |
| 誰もいなくなったとき | いつもどおり止まったままです。`resume` を送ると、次に誰かが入ったときから動きます |
| force-sync（15分ごとのセーブ） | 止めている間は何もしません（元からの作り） |
| 長く止めたとき | ルーターによっては、通信のない接続を切ることがあります |

## 仕組み（作業する人向け）

- Nettool の命令 `SRVC_PAUSE`(16) と `SRVC_RESUME`(17) を足しました（`network/network_cmd.h`、`network/network_cmd_ingame.cc`、`nettools/nettool.cc`）。
- `karte_t::server_admin_pause` が立っている間は、人が入ったとき（`nwc_join_t`）と同期のあと（`network_game_set_pause`）にサーバーを再開しません（`simworld.h`、`simworld.cc`）。
- Windows の Nettool.exe は `make -C nettools CFG=win64 OS_OPT="-static -static-libgcc -static-libstdc++" LDFLAGS="-static -static-libgcc -static-libstdc++"` で作ります（`build/win64/nettool/nettool.exe`）。
