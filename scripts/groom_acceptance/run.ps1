param(
    [Parameter(Mandatory=$true)][string]$Editor,
    [Parameter(Mandatory=$true)][string]$Project,
    [Parameter(Mandatory=$true)][string]$Work,
    [Parameter(Mandatory=$true)][ValidateSet('import','reload','visual','baseline')][string]$Mode,
    [ValidateSet('RE4','PRAGMATA')][string]$Game='PRAGMATA'
)
$ErrorActionPreference = 'Stop'
$workPath = [IO.Path]::GetFullPath($Work)
New-Item -ItemType Directory -Force -Path $workPath | Out-Null
$fixture = Join-Path $PSScriptRoot '../../docs/acceptance/evidence/2026-11-29-groom-appearance/source.json'
Copy-Item -LiteralPath $fixture -Destination (Join-Path $workPath 'source.json') -Force
$env:RE2UE_GROOM_CHECK_DIR = $workPath
$env:RE2UE_GROOM_CHECK_MODE = $Mode
$env:RE2UE_GROOM_CHECK_GAME = $Game
$script = if ($Mode -eq 'visual') { 'appearance_capture.py' } else { 'public_import.py' }
$result = if ($Mode -eq 'visual') { "visual-$Game/capture.json" } else { "$Mode.json" }
$result = Join-Path $workPath $result
$started = [DateTime]::UtcNow
& $Editor $Project '/Engine/Maps/Entry' '-unattended' '-nosound' '-nop4' '-RenderOffscreen' '-d3d12' '-sm6' '-NoLiveCoding' '-NoSaveConfig' '-NoCrashDialog' "-abslog=$workPath/$Mode-$Game.log" "-ExecutePythonScript=$PSScriptRoot/$script"
if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath $result) -or (Get-Item -LiteralPath $result).LastWriteTimeUtc -lt $started) {
    throw "UE did not produce a fresh report. See $workPath/$Mode-$Game.log"
}
$report = Get-Content -LiteralPath $result -Raw | ConvertFrom-Json
if (!$report.done) { throw $report.error }
Write-Output $result
