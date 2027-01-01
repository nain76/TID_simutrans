# 【動画】断面セーブ: サーバーのセーブを1日1回、日付の名前で残し、古いものを間引く。
# 発展タイムラプスやビフォーアフターの材料にする。autosave.bat の 15 分ごとのセーブの後に呼ぶ:
#   powershell -NoProfile -ExecutionPolicy Bypass -File .\film_danmen.ps1
# 残し方: 直近 14 日は毎日、1 年までは週に 1 つ（その週で一番古いもの）、それより前は月に 1 つ。
# 試すだけ（コピーも削除もしない）: -WhatIf
param(
	[string]$Source = "server8634-network.sve",   # 15 分ごとに nettool が書き出すセーブ
	[string]$SaveDir = "save",                    # 断面を置くフォルダ（発展タイムラプスはここを探す）
	[string]$Prefix = "danmen8634_",              # 断面の名前の先頭。「発展に使うセーブ名の先頭」に入れる
	[int]$Hour = 6,                               # この時刻より後の最初のセーブを、その日の断面にする
	[int]$EveryDays = 1,                          # 何日ごとに残すか
	[int]$DailyDays = 14,                         # 毎日残す日数
	[int]$WeeklyDays = 365,                       # 週に 1 つ残す日数（それより前は月に 1 つ）
	[switch]$WhatIf
)
$ErrorActionPreference = "Stop"
if ($PSScriptRoot) { Set-Location -LiteralPath $PSScriptRoot }
$log = Join-Path $SaveDir "danmen.log"
function Write-Log([string]$text) {
	$line = (Get-Date).ToString("yyyy-MM-dd HH:mm:ss") + " " + $text
	Write-Host $line
	if (-not $WhatIf) { Add-Content -LiteralPath $log -Value $line -Encoding UTF8 }
}

$pattern = '^' + [regex]::Escape($Prefix) + '(\d{8})\.sve$'
function Get-Snapshots {
	$list = @()
	foreach ($file in @(Get-ChildItem -LiteralPath $SaveDir -File)) {
		if ($file.Name -match $pattern) {
			$list += New-Object PSObject -Property @{ File = $file; Date = [datetime]::ParseExact($Matches[1], "yyyyMMdd", $null) }
		}
	}
	return @($list | Sort-Object Date)
}

$now = Get-Date
$today = $now.Date
$snaps = Get-Snapshots

# 1. today's snapshot
$last = [datetime]::MinValue
if ($snaps.Count -gt 0) { $last = $snaps[-1].Date }
if ($now.Hour -ge $Hour -and ($today - $last).TotalDays -ge $EveryDays) {
	if (-not (Test-Path -LiteralPath $Source)) {
		Write-Log ("元のセーブがありません: " + $Source)
	}
	else {
		$name = $Prefix + $today.ToString("yyyyMMdd") + ".sve"
		$target = Join-Path $SaveDir $name
		if ($WhatIf) { Write-Host ("残す（試しなので何もしない）: " + $name) }
		else {
			# first a temporary name, so a broken copy never looks like a snapshot
			$temp = $target + ".tmp"
			Copy-Item -LiteralPath $Source -Destination $temp -Force
			(Get-Item -LiteralPath $temp).LastWriteTime = (Get-Item -LiteralPath $Source).LastWriteTime
			Move-Item -LiteralPath $temp -Destination $target -Force
			Write-Log ("残しました: " + $name)
		}
		$snaps = Get-Snapshots
	}
}

# 2. thin out: in each day / week / month the oldest one stays
$kept = @{}
foreach ($snap in $snaps) {
	$age = ($today - $snap.Date).TotalDays
	if ($age -le $DailyDays) { $key = "d" + $snap.Date.ToString("yyyyMMdd") }
	elseif ($age -le $WeeklyDays) { $key = "w" + $snap.Date.AddDays(-((([int]$snap.Date.DayOfWeek) + 6) % 7)).ToString("yyyyMMdd") }
	else { $key = "m" + $snap.Date.ToString("yyyyMM") }
	if (-not $kept.ContainsKey($key)) { $kept[$key] = $true; continue }
	if ($WhatIf) { Write-Host ("消す（試しなので何もしない）: " + $snap.File.Name) }
	else {
		Remove-Item -LiteralPath $snap.File.FullName
		Write-Log ("間引きました: " + $snap.File.Name)
	}
}
