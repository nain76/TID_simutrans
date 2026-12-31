# TID_simutrans: グラフィック・動画などの日本語訳を Simutrans の text\ja.tab に追記する
# 使い方: ja_tsuiki.bat をダブルクリック（Simutrans のフォルダを聞かれたら、exe がある所を入れる）
#         または  powershell -ExecutionPolicy Bypass -File ja_tsuiki.ps1 [Simutrans のフォルダ]
# 何度実行しても大丈夫（前に足した分を消してから足し直す）。ja.tab は毎回控えを作る。
param([string]$Folder = "")

$ErrorActionPreference = "Stop"
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$begin = "# >>> TID_simutrans ja_tsuiki ここから（自動で追記。この行から「ここまで」の行までは手で直さない）"
$end = "# <<< TID_simutrans ja_tsuiki ここまで"

function Find-JaTab([string]$dir) {
	if ($dir -eq "") { return $null }
	$dir = $dir.Trim().Trim('"')
	foreach ($d in @($dir, (Join-Path $dir ".."))) {
		$p = Join-Path (Join-Path $d "text") "ja.tab"
		if (Test-Path -LiteralPath $p) { return (Resolve-Path -LiteralPath $p).Path }
	}
	return $null
}

$ja = Find-JaTab $Folder
if ($null -eq $ja) { $ja = Find-JaTab $here }
while ($null -eq $ja) {
	Write-Host "Simutrans のフォルダ（sim-WinGDI-OTRP-TID.exe と text フォルダがある所）を入れてください。"
	Write-Host "（エクスプローラーからフォルダをこの画面にドラッグしてもよい。何も入れずに Enter でやめる）"
	$answer = Read-Host "フォルダ"
	if ($answer.Trim() -eq "") { Write-Host "やめました。"; exit 1 }
	$ja = Find-JaTab $answer
	if ($null -eq $ja) { Write-Host "そのフォルダには text\ja.tab がありません。" -ForegroundColor Yellow }
}
$text = Split-Path -Parent $ja

$dataPath = Join-Path $here "ja_tsuiki.txt"
if (-not (Test-Path -LiteralPath $dataPath)) { Write-Host "ja_tsuiki.txt が見つかりません。zip の中身を全部同じフォルダに出してください。" -ForegroundColor Red; exit 1 }
$utf8 = New-Object System.Text.UTF8Encoding($false)
$data = [System.IO.File]::ReadAllLines($dataPath, $utf8) | Where-Object { $_ -ne "" }
if (($data.Count % 2) -ne 0) { Write-Host "ja_tsuiki.txt が壊れています（行の数が奇数）。" -ForegroundColor Red; exit 1 }

# 読む（先頭の BOM はあればそのまま残す）
$bytes = [System.IO.File]::ReadAllBytes($ja)
$bom = ($bytes.Length -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF)
$start = 0
if ($bom) { $start = 3 }
$content = $utf8.GetString($bytes, $start, $bytes.Length - $start)
$nl = "`n"
if ($content.Contains("`r`n")) { $nl = "`r`n" }
$lines = New-Object System.Collections.Generic.List[string]
foreach ($l in ($content -split "\r?\n")) { $lines.Add($l) }
if (-not $lines[0].StartsWith([string][char]0xA7)) {
	Write-Host "注意: ja.tab の 1 行目が「§」で始まっていません。UTF-8 の ja.tab でないかもしれません。" -ForegroundColor Yellow
}

# 前に足した分を消す
$removed = 0
$b = $lines.IndexOf($begin)
if ($b -ge 0) {
	$e = $lines.IndexOf($end, $b)
	if ($e -lt 0) { $e = $lines.Count - 1 }
	$removed = $e - $b + 1
	$lines.RemoveRange($b, $removed)
}
else {
	# 前の版の説明どおり手で貼り付けた分（「# TID_simutrans: texts added」の行から最後まで）
	for ($i = 1; $i -lt $lines.Count; $i++) {
		if ($lines[$i] -match '^\W?# TID_simutrans: texts added') {
			$removed = $lines.Count - $i
			$lines.RemoveRange($i, $removed)
			break
		}
	}
}
# 最後の空の行を消す（空の行があると、そこから下の「元の文・訳」の組がずれて訳が効かなくなる）
while ($lines.Count -gt 1 -and $lines[$lines.Count - 1].Trim() -eq "") { $lines.RemoveAt($lines.Count - 1) }

$lines.Add($begin)
foreach ($l in $data) { $lines.Add($l) }
$lines.Add($end)

$backup = "$ja.bak_" + (Get-Date -Format "yyyyMMdd_HHmmss")
Copy-Item -LiteralPath $ja -Destination $backup
$out = $utf8.GetBytes(($lines -join $nl) + $nl)
if ($bom) { $out = [byte[]](0xEF, 0xBB, 0xBF) + $out }
[System.IO.File]::WriteAllBytes($ja, $out)

# 前に案内した、text フォルダに置くと別の言語として読まれてしまうファイルを片付ける
foreach ($name in @("ja_tid.tab", "en_tid.tab", "ja_tid_add.tab", "en_tid_add.tab")) {
	$p = Join-Path $text $name
	if (Test-Path -LiteralPath $p) { Remove-Item -LiteralPath $p; Write-Host "片付けました: $p" }
}

Write-Host ""
Write-Host ("追記しました: {0}（訳 {1} 件）" -f $ja, ($data.Count / 2)) -ForegroundColor Green
if ($removed -gt 0) { Write-Host "前に足してあった分（$removed 行）は消してから足し直しました。" }
Write-Host "元のファイルの控え: $backup"
Write-Host "ゲームを起動し直すと、グラフィック・動画の画面が日本語になります。"
Write-Host "ランチャーで遊んでいる場合、同期で ja.tab が元に戻ります。サーバーの管理者がサーバー側の ja.tab に追記して、公開し直してください。"
