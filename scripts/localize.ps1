param([Parameter(Mandatory=$true)][string]$ProjectRoot)
$ErrorActionPreference = 'Stop'
$repo = (Split-Path $PSScriptRoot).Replace('\', '/')
$cfg = Get-Content -LiteralPath (Join-Path $ProjectRoot '.ue-py-config.json') -Raw | ConvertFrom-Json
$output = "$repo/Content/Localization/RE2UE"
$config = "$repo/Saved/Localization/RE2UE.ini"
New-Item -ItemType Directory -Force -Path (Split-Path $config), $output | Out-Null
@"
[CommonSettings]
SourcePath=$output
DestinationPath=$output
GatheredSourceBasePath=$repo
ManifestName=RE2UE.manifest
ArchiveName=RE2UE.archive
ResourceName=RE2UE.locres
NativeCulture=en
CulturesToGenerate=en
CulturesToGenerate=zh-Hans

[GatherTextStep0]
CommandletClass=GatherTextFromSource
SearchDirectoryPaths=$repo/Source
SearchDirectoryPaths=$repo/Config/Localization
ExcludePathFilters=$repo/Source/RE2UEEditor/Private/Tests/*
FileNameFilters=*.h
FileNameFilters=*.cpp
FileNameFilters=ImportOptionEnums.ini

[GatherTextStep1]
CommandletClass=GenerateGatherManifest

[GatherTextStep2]
CommandletClass=GenerateGatherArchive

[GatherTextStep3]
CommandletClass=GenerateTextLocalizationResource
bValidateFormatPatterns=true
"@ | Set-Content -LiteralPath $config -Encoding utf8
& (Join-Path $cfg.engine_root 'Binaries/Win64/UnrealEditor-Cmd.exe') -run=GatherText "-config=$config" -unattended -nop4 -nosplash -NullRHI -stdout -FullStdOutLogOutput
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
# UE may write UTF-8 without a BOM; Windows PowerShell defaults to the local code page.
# Explicit UTF-8 also honors UTF-16 BOMs. Keep the editable catalogs as UTF-8.
Get-ChildItem -LiteralPath $output -Recurse -File | Where-Object Extension -In '.manifest', '.archive' | ForEach-Object {
    $text = Get-Content -LiteralPath $_.FullName -Raw -Encoding utf8
    Set-Content -LiteralPath $_.FullName -Value $text -Encoding utf8 -NoNewline
}
