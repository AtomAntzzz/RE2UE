param(
    [Parameter(Mandatory=$true)][string]$ProjectRoot,
    [Parameter(Mandatory=$true)][string]$SourceRoot,
    [Parameter(Mandatory=$true)][string]$ReportDirectory,
    [int]$Limit = 0,
    [string]$Filter = 'RE2UE.Survey.DD2Meshes'
)
$ErrorActionPreference = 'Stop'
$cfg = Get-Content -LiteralPath (Join-Path $ProjectRoot '.ue-py-config.json') -Raw | ConvertFrom-Json
$ReportDirectory = [System.IO.Path]::GetFullPath($ReportDirectory)
New-Item -ItemType Directory -Path $ReportDirectory -Force | Out-Null
$env:RE2UE_TEST_SOURCE_ROOT = $SourceRoot
$env:RE2UE_TEST_CURRENT_SOURCE_ROOT = $SourceRoot
$env:RE2UE_SURVEY_REPORT = Join-Path $ReportDirectory 'results.jsonl'
$env:RE2UE_SURVEY_LIMIT = [string]$Limit
$testReport = Join-Path $ReportDirectory 'automation'
& (Join-Path $cfg.engine_root 'Binaries/Win64/UnrealEditor-Cmd.exe') (Join-Path $cfg.project_root ($cfg.project_name + '.uproject')) /Engine/Maps/Entry -unattended -nop4 -nosplash -NullRHI ("-ExecCmds=Automation RunTests $Filter") '-TestExit=Automation Test Queue Empty' ('-ReportExportPath=' + $testReport) -stdout -FullStdOutLogOutput *> (Join-Path $ReportDirectory 'editor.log')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
$result = Get-Content -LiteralPath (Join-Path $testReport 'index.json') -Raw | ConvertFrom-Json
$result | Select-Object succeeded,succeededWithWarnings,failed,notRun,inProcess | Format-List
if ($result.failed -gt 0 -or ($result.succeeded + $result.succeededWithWarnings) -eq 0 -or $result.notRun -gt 0 -or $result.inProcess -gt 0) { exit 1 }
