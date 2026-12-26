# マップの紹介動画を自動で撮る

短い「撮影台本」を渡すと、ゲームがカメラを動かして動画を書き出します。1コマごとにゲームの時間を進めるので、重いマップでもカクつきません。

動画（mp4）を作るには [ffmpeg](https://ffmpeg.org/) が必要です。`ffmpeg` をどこからでも実行できる状態（PATHが通った状態）にするか、Windowsなら `ffmpeg.exe` をsimutransのexeと同じフォルダに置いてください。

## コマンドで撮る

```
sim -load セーブ名 -film 台本.txt -film_out 動画.mp4
```

- `-film_preview` を付けると、動画の代わりに各場面の静止画を1枚ずつ保存します（`動画_shot01.png` など）。構図の確認用です。
- `-film_out` の名前が `.mp4` で終わらないときは、全コマを連番PNGで保存します。この場合、ffmpegは要りません。字幕は入りません。
- 撮り終わるとゲームは終了します。セーブデータは変更しません。

## AIに撮ってもらう

`-mcp-port 13400` を付けてゲームを起動すると、内蔵のMCPサーバーにAIがつながります。AIは `run_squirrel` で街や列車のデータを調べ、`record_film` で撮影します。`preview` を `true` にすると静止画だけを保存するので、AIが構図を見て台本を直せます。

## 台本の書き方

```
# 1行が1場面。#の後ろはメモ
size 1280x720
fps 30
shot seconds=6 at=town:largest zoom=0.4-0.6 hour=15-17.5 text="私の街"
shot seconds=7 at=convoy:best wait=town:largest zoom=2 scene=night fade=0.4
```

| 言葉 | 意味 |
|---|---|
| `at=` | 映す場所（必須）。列車などの編成を指定すると追いかける |
| `to=` | `at` からここまでカメラを動かす |
| `seconds=6` | 場面の長さ（最初は5） |
| `zoom=0.5-0.8` | 拡大率。1が原寸、範囲は0.125〜4。`a-b` でゆっくり変わる |
| `hour=17-18.5` | 光の時刻。`a-b` で変わる |
| `move=3,1` | 画面の右へ3マス、下へ1マス分動かす |
| `wait=` | 撮る前に時間を進める。秒数か、`at` の編成が近くに来る場所（`tile:126,108` など。最長でゲーム内の10分相当まで待つ） |
| `speed=2` | ゲームの速さ。0で静止 |
| `fade=0.5` | 前の場面から0.5秒かけて切り替える |
| `text="..."` | 字幕（mp4だけ） |
| `scene=` | `mist` `day` `model` `sunset` `night` `rain` `fireworks` `old`（最初は `day`） |
| 効果 | `tint` `shadows` `sparkle` `glow` `clouds` `mist` `particles` `reflections` `shafts` `lights` `rain` `fireworks` に `=1` か `=0` |
| `style=` | `none` `vivid` `film` `miniature` `sepia` |
| `shadow_strength=` | 影の濃さ、0〜100 |

場所の書き方:

- `town:largest`（一番大きい街）、`town:街の名前`、`town:3`（3番目）
- `station:busiest`（一番乗り降りが多い駅）、`station:駅の名前`
- `convoy:best`（今年一番稼いだ編成）、`convoy:longest`（一番長い編成）、`convoy:編成の名前`
- `tile:x,y`（座標）

名前に空白があるときは `at="town:New Town"` のように囲みます。

ネットワーク対戦中は撮影できません。
