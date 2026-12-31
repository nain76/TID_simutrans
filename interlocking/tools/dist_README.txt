TID_simutrans（Simutrans OTRP v64.3.1 ベース） Windows 64bit 版
ビルド元: nain76/TID_simutrans ブランチ claude/laughing-curie-1apqbj（コミット @COMMIT@）

この exe には次の 4 つの機能が入っています。
  【連動盤】信号制御盤 … 駅の信号と進路をブラウザの盤で扱う
  【TID】全区間在線・路線盤 … 路線全体の在線・列番・遅れを TID 風に見る
  【グラフィック】見た目の効果 … 時間帯の光、影、雨、明かり、花火、撮影モードなど
  【動画】動画撮影 … ゲームが自分でカメラを動かして動画を撮る
改善を頼むときは、どの機能の話かを【】で書いてください。

■ 入れ方
1. sim-WinGDI-OTRP-TID.exe を Simutrans のフォルダ（今の exe と同じ所）に置く。
2. interlocking_panel フォルダを、同じく Simutrans のフォルダに置く。
3. text フォルダの ja_tid_add.tab の中身を、Simutrans の text フォルダにある ja.tab の
   いちばん最後に貼り付けて保存する（文字コードは UTF-8 のまま）。グラフィック・動画の画面の文が
   日本語になる。ja.tab は上書きしないこと（ほかの画面の訳がなくなる）。元のファイルは念のため控えておく。
   英語で遊ぶときは en_tid_add.tab を en.tab の最後に同じように足す。
   新しい版に入れ替えるときは、新しい ja_tid_add.tab をまた最後に足せばよい（同じ文は後ろの訳が使われる）。
   気になるなら、前に足した部分（先頭が「# TID_simutrans」の行から下）を消してから足す。
4. 動画を撮るなら film_helper.ps1 も exe と同じフォルダに置き、ffmpeg.exe も同じフォルダに置く
   （ffmpeg は https://ffmpeg.org/download.html から）。

■ 使い方
【連動盤】【TID】 ゲームでマップを開き、ブラウザで http://127.0.0.1:13360/ を開く。
  ネットワークゲームでは、サーバも参加者も同じ exe にし、それぞれの PC のブラウザで開く。
【グラフィック】 ゲームの「設定」→「画面設定」で効果を選ぶ。撮影モードもここ。
【動画】 「画面設定」の「動画を撮る」から。

■ 詳しい説明（リポジトリの中）
  全体の案内と機能の一覧 … project/README.md
  変更の記録 … project/CHANGELOG.md、改善の頼み方 … project/REQUESTS.md
  連動盤・TID … interlocking/README.md
  グラフィック … project/graphics.md、動画 … documentation/film.md

■ 注意
- 連動盤のデータはゲームのセーブに入ります。前の版の exe では一部が読み込まれません。
- グラフィック・動画はセーブにもネットワークゲームの同期にも影響しません。設定は
  ユーザーフォルダの visual_effects.tab に入ります。
