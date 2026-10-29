param([Parameter(Mandatory=$true)][string]$ProjectRoot, [string]$Filter = 'RE2UE')
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot
$cfg = Get-Content -LiteralPath (Join-Path $ProjectRoot '.ue-py-config.json') -Raw | ConvertFrom-Json
$env:RE2UE_TEST_PACKAGE = Join-Path $repo 'docs/superpowers/plans/evidence/2026-10-29/DD2.reassetlib'
$report = Join-Path $repo 'Saved/Tests'
$resultFile = Join-Path $report 'index.json'
if (Test-Path -LiteralPath $resultFile) { Remove-Item -LiteralPath $resultFile }
& (Join-Path $cfg.engine_root 'Binaries/Win64/UnrealEditor-Cmd.exe') (Join-Path $cfg.project_root ($cfg.project_name + '.uproject')) /Engine/Maps/Entry -unattended -nop4 -nosplash -NullRHI ("-ExecCmds=Automation RunTests $Filter") '-TestExit=Automation Test Queue Empty' ('-ReportExportPath=' + $report) -stdout -FullStdOutLogOutput
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
if (!(Test-Path -LiteralPath $resultFile)) { throw 'Automation report missing' }
$result = Get-Content -LiteralPath $resultFile -Raw | ConvertFrom-Json
if ($result.failed -gt 0 -or $result.succeeded -eq 0) { exit 1 }
exit 0
