param([Parameter(Mandatory=$true)][string]$ProjectRoot)
$ErrorActionPreference = 'Stop'
$cfg = Get-Content -LiteralPath (Join-Path $ProjectRoot '.ue-py-config.json') -Raw | ConvertFrom-Json
& (Join-Path $cfg.engine_root 'Build/BatchFiles/Build.bat') ($cfg.project_name + 'Editor') Win64 Development ('-Project=' + (Join-Path $cfg.project_root ($cfg.project_name + '.uproject'))) -WaitMutex -gather
exit $LASTEXITCODE
