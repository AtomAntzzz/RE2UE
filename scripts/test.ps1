param([Parameter(Mandatory=$true)][string]$ProjectRoot, [string]$Filter = 'RE2UE', [string]$SourceRoot)
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot
$testConfig = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'Test.local.json') -Raw | ConvertFrom-Json
$env:RE2UE_TEST_SOURCE_ROOT = if ($SourceRoot) { $SourceRoot } else { $testConfig.source_root }
$env:RE2UE_TEST_CURRENT_SOURCE_ROOT = $env:RE2UE_TEST_SOURCE_ROOT
$cfg = Get-Content -LiteralPath (Join-Path $ProjectRoot '.ue-py-config.json') -Raw | ConvertFrom-Json
$env:RE2UE_TEST_PACKAGE = Join-Path $repo 'docs/superpowers/plans/evidence/2026-10-29/DD2.reassetlib'
$env:RE2UE_TEST_BC7 = Join-Path $repo 'Saved/Fixtures/sample.bc7'
$env:RE2UE_TEST_REFERENCE = Join-Path $repo '.superpowers/reference'
$report = Join-Path $repo 'Saved/Tests'
$resultFile = Join-Path $report 'index.json'
if (Test-Path -LiteralPath $resultFile) { Remove-Item -LiteralPath $resultFile }
& (Join-Path $cfg.engine_root 'Binaries/Win64/UnrealEditor-Cmd.exe') (Join-Path $cfg.project_root ($cfg.project_name + '.uproject')) /Engine/Maps/Entry -unattended -nop4 -SCCProvider=None -nosplash -NullRHI ("-ExecCmds=Automation RunTests $Filter") '-TestExit=Automation Test Queue Empty' ('-ReportExportPath=' + $report) -stdout -FullStdOutLogOutput
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
if (!(Test-Path -LiteralPath $resultFile)) { throw 'Automation report missing' }
$result = Get-Content -LiteralPath $resultFile -Raw | ConvertFrom-Json
if ($result.failed -gt 0 -or ($result.succeeded + $result.succeededWithWarnings) -eq 0 -or $result.notRun -gt 0 -or $result.inProcess -gt 0) { exit 1 }
exit 0
