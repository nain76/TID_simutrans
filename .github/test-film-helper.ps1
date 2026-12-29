# Tests simutrans/film_helper.ps1 against a local server, which stands in for VOICEVOX and the Claude API
$ErrorActionPreference = 'Stop'
$utf8 = New-Object System.Text.UTF8Encoding($false)
$url = 'http://127.0.0.1:50921'
$text = -join [char[]](0x5DDD, 0x91CE, 0x306E, 0x7D39, 0x4ECB, 0x3002)
$server = Start-Job -ArgumentList $url -ScriptBlock {
    param($url)
    $utf8 = New-Object System.Text.UTF8Encoding($false)
    $listener = New-Object System.Net.HttpListener
    $listener.Prefixes.Add($url + '/')
    $listener.Start()
    for ($i = 0; $i -lt 3; $i++) {
        $c = $listener.GetContext()
        $reader = New-Object System.IO.StreamReader($c.Request.InputStream, $utf8)
        $body = $reader.ReadToEnd()
        if ($c.Request.Url.AbsolutePath -eq '/audio_query') { $answer = [Uri]::UnescapeDataString($c.Request.Url.Query) }
        elseif ($c.Request.Url.AbsolutePath -eq '/synthesis') { $answer = $body }
        else {
            $prompt = ($body | ConvertFrom-Json).messages[0].content
            $answer = @{ stop_reason = 'end_turn'; content = @(@{ type = 'text'; text = $prompt }) } | ConvertTo-Json -Depth 5
        }
        $bytes = $utf8.GetBytes($answer)
        $c.Response.OutputStream.Write($bytes, 0, $bytes.Length)
        $c.Response.Close()
    }
}
Start-Sleep -Seconds 3
$helper = Join-Path $PSScriptRoot '..\simutrans\film_helper.ps1'
$in = Join-Path $env:TEMP 'film in.txt'
$out = Join-Path $env:TEMP 'film out.txt'
[IO.File]::WriteAllText($in, $text, $utf8)
$env:VOICEVOX_URL = $url
$env:ANTHROPIC_BASE_URL = $url
$env:ANTHROPIC_API_KEY = 'dummy'
foreach ($mode in 'voice', 'plan') {
    if (Test-Path $out) { Remove-Item $out }
    powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $helper $mode $in $out 3
    if ($LASTEXITCODE -ne 0) { Receive-Job $server; throw "$mode failed" }
    $answer = [IO.File]::ReadAllText($out, $utf8)
    if (-not $answer.Contains($text)) { throw "$mode gave: $answer" }
    Write-Host "$mode ok"
}
