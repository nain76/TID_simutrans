TID_simutrans ランチャー配布用の追加ファイル（サーバーの管理者向け）
ビルド元: nain76/TID_simutrans ブランチ claude/laughing-curie-1apqbj（コミット @COMMIT@）

ランチャーで配れるものだけを入れてあります（film_helper.ps1・il_cli.py と ffmpeg.exe は入っていません）。
  sim-WinGDI-OTRP-TID.exe … 本体（【連動盤】【TID】【グラフィック】【動画】入り）
  interlocking_panel\     … 【連動盤】【TID】の盤
  script\                 … ゲームの共通スクリプト（.nut）。古いままだと、pak の tool フォルダの
                            スクリプトツールが選べない（選んでも虫眼鏡に戻る）
  text\ja.tab、en.tab     … OTRP v64.3.1 の訳に、グラフィック・動画などの訳を足したもの

■ 手順
1. サーバーの Simutrans のフォルダ（例: C:\NANS_CC_test_20261018）の text\ja.tab・en.tab と
   script フォルダを、念のため控える。
2. この zip の中身を、サーバーの Simutrans のフォルダにそのまま上書きで展開する
   （exe・interlocking_panel・script・text が、今あるものと同じ所に入る）。
3. text フォルダに ja_tid.tab・en_tid.tab・ja_tid_add.tab・en_tid_add.tab が残っていたら消す
   （text フォルダの .tab は言語として読まれるため）。
4. サーバー管理ツールで、本体に sim-WinGDI-OTRP-TID.exe を選び、「追加で配るもの」で
   interlocking_panel が選ばれていることを確かめて、「公開し直す」。
5. 友人がランチャーで同期すると届く。ゲームを起動し直すと、グラフィック・動画の画面が日本語になる。

■ 注意
- text\ja.tab は丸ごと入れ替わります。サーバーの ja.tab を自分で直していた場合は上書きせず、
  ja_tab_tsuiki.zip の ja_tsuiki.bat でサーバーの ja.tab に訳を足してから公開し直してください。
- 動画撮影の補助（film_helper.ps1）と ffmpeg.exe はランチャーでは配れません。動画を撮る人だけが、
  TID-simutrans-extras の zip から自分で置きます。
