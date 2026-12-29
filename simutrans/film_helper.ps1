# Helper of the film recorder, started by the game:
#   voice TEXTFILE WAVFILE SPEAKER   reads a text with VOICEVOX (must be running on this computer)
#   plan PROMPTFILE ANSWERFILE       asks Claude to write the film script
param([string]$Mode, [string]$InFile, [string]$OutFile, [string]$Speaker = '3')
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$utf8 = New-Object System.Text.UTF8Encoding($false)

function Invoke-Voice([string]$text) {
    $base = $env:VOICEVOX_URL
    if (-not $base) { $base = 'http://127.0.0.1:50021' }
    $query = Invoke-WebRequest -UseBasicParsing -Method Post -TimeoutSec 30 -Uri ($base + '/audio_query?speaker=' + $Speaker + '&text=' + [Uri]::EscapeDataString($text))
    Invoke-WebRequest -UseBasicParsing -Method Post -TimeoutSec 120 -Uri ($base + '/synthesis?speaker=' + $Speaker) -ContentType 'application/json' -Body $query.RawContentStream.ToArray() -OutFile $OutFile
}

function Invoke-ClaudeApi([string]$prompt) {
    [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
    $base = $env:ANTHROPIC_BASE_URL
    if (-not $base) { $base = 'https://api.anthropic.com' }
    $body = @{
        model = 'claude-opus-5-6'
        max_tokens = 16000
        output_config = @{ effort = 'medium' }
        fallbacks = 'default'
        messages = @(@{ role = 'user'; content = $prompt })
    } | ConvertTo-Json -Depth 5
    $headers = @{
        'x-api-key' = $env:ANTHROPIC_API_KEY
        'anthropic-version' = '2026-10-21'
        'anthropic-beta' = 'server-side-fallback-2026-07-01'
    }
    $response = Invoke-WebRequest -UseBasicParsing -Method Post -TimeoutSec 300 -Uri ($base + '/v1/messages') -Headers $headers -ContentType 'application/json; charset=utf-8' -Body $utf8.GetBytes($body)
    $answer = $utf8.GetString($response.RawContentStream.ToArray()) | ConvertFrom-Json
    if ($answer.stop_reason -ne 'end_turn') { throw ('Claude stopped: ' + $answer.stop_reason) }
    return (@($answer.content | Where-Object { $_.type -eq 'text' } | ForEach-Object { $_.text }) -join "`n")
}

function Invoke-ClaudeCode([string]$prompt) {
    # Claude Code, uses the own sign-in of the user
    $OutputEncoding = $utf8
    try { [Console]::OutputEncoding = $utf8 } catch { }
    # no project files around it
    $folder = [IO.Path]::Combine([IO.Path]::GetTempPath(), 'simutrans_film')
    [void][IO.Directory]::CreateDirectory($folder)
    Set-Location -LiteralPath $folder
    # names in the game could hide instructions: the AI only writes text, it must not run anything
    $lines = $prompt | & claude -p --output-format text --disable-slash-commands --disallowedTools 'Bash,Edit,Write,NotebookEdit,WebFetch,WebSearch,Agent'
    if ($LASTEXITCODE -ne 0) { throw ('claude: ' + ($lines -join ' ')) }
    return ($lines -join "`n")
}

try {
    $InFile = [IO.Path]::GetFullPath([IO.Path]::Combine((Get-Location).ProviderPath, $InFile))
    $OutFile = [IO.Path]::GetFullPath([IO.Path]::Combine((Get-Location).ProviderPath, $OutFile))
    $text = [IO.File]::ReadAllText($InFile, $utf8)
    if ($Mode -eq 'voice') {
        Invoke-Voice $text
    }
    elseif ($Mode -eq 'plan') {
        if ($env:ANTHROPIC_API_KEY) { $answer = Invoke-ClaudeApi $text }
        elseif (Get-Command claude -ErrorAction SilentlyContinue) { $answer = Invoke-ClaudeCode $text }
        else {
            [Console]::Error.WriteLine('NO_AI')
            exit 2
        }
        [IO.File]::WriteAllText($OutFile, $answer, $utf8)
    }
    else { exit 3 }
    exit 0
}
catch {
    $message = $_.Exception.Message
    if ($_.ErrorDetails -and $_.ErrorDetails.Message) { $message += ' ' + $_.ErrorDetails.Message }
    [Console]::Error.WriteLine($message)
    exit 1
}
