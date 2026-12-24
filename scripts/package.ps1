<#
.SYNOPSIS
    Packages the built SkyChat plugin as the loose mod "SkyChat Relay" under dist/.
.DESCRIPTION
    Copies plugin/build/release/SkyChat.dll and plugin/dist/SKSE/Plugins/SkyChat.ini
    into dist/SkyChat Relay/SKSE/Plugins/, and the licence files into its
    Docs/SkyChat Relay/. It does not build (run scripts/build-plugin.ps1
    first) and does not install anything: copying the folder into a mod manager is up to you.
    Works in Windows PowerShell 5.1 and PowerShell 7.
.PARAMETER Zip
    Also makes the zip that people install, dist/SkyChat Relay-<version>.zip, replacing an older one.
    It has the fomod folder too, which tells mod managers the mod's name and version.
.EXAMPLE
    powershell -NoProfile -File scripts/package.ps1 -Zip
#>
[CmdletBinding()]
param(
  [switch]$Zip
)

$ErrorActionPreference = 'Stop'

$repo = Split-Path -Parent $PSScriptRoot
$dll = Join-Path $repo 'plugin\build\release\SkyChat.dll'
$ini = Join-Path $repo 'plugin\dist\SKSE\Plugins\SkyChat.ini'
$fonts = Join-Path $repo 'plugin\dist\SKSE\Plugins\Fonts'
$outDir = Join-Path $repo 'dist\SkyChat Relay\SKSE\Plugins'
$licences = @('LICENSE', 'LICENSE-EXCEPTIONS.md', 'THIRD-PARTY-NOTICES.txt')
$docsDir = Join-Path $repo 'dist\SkyChat Relay\Docs\SkyChat Relay'

if (-not (Test-Path -LiteralPath $dll)) {
  throw "SkyChat.dll has not been built: $dll is missing. Run scripts\build-plugin.ps1 first."
}
if (-not (Test-Path -LiteralPath $ini)) {
  throw "SkyChat.ini is missing: $ini"
}
if (-not (Test-Path -LiteralPath $fonts -PathType Container)) {
  throw "The Fonts folder is missing: $fonts. The window needs the IBM Plex fonts shipped with the mod."
}

New-Item -ItemType Directory -Force -Path $outDir | Out-Null
Copy-Item -LiteralPath $dll -Destination $outDir -Force
Copy-Item -LiteralPath $ini -Destination $outDir -Force
Copy-Item -LiteralPath $fonts -Destination $outDir -Recurse -Force
# The GPL asks for its text, and the libraries for their notices, wherever the DLL goes.
New-Item -ItemType Directory -Force -Path $docsDir | Out-Null
foreach ($name in $licences) {
  Copy-Item -LiteralPath (Join-Path $repo $name) -Destination $docsDir -Force
}

Write-Host "Packaged into: $(Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $outDir)))\SkyChat Relay"
$files = @('SkyChat.dll', 'SkyChat.ini') + @(Get-ChildItem -LiteralPath (Join-Path $outDir 'Fonts') -File -Recurse | ForEach-Object { $_.FullName.Substring($outDir.Length + 1) })
foreach ($name in $files) {
  $path = Join-Path $outDir $name
  $hash = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
  '{0}  {1,9} bytes  SHA256 {2}' -f $name, (Get-Item -LiteralPath $path).Length, $hash | Write-Host
}

if ($Zip) {
  $version = (Get-Content -LiteralPath (Join-Path $repo 'plugin\vcpkg.json') -Raw | ConvertFrom-Json).'version-string'
  $zipFile = Join-Path $repo "dist\SkyChat Relay-$version.zip"
  if (Test-Path -LiteralPath $zipFile) { Remove-Item -LiteralPath $zipFile }
  # Windows' own tar: Compress-Archive in 5.1 writes backslashes into the zip's paths.
  & "$env:SystemRoot\System32\tar.exe" -a -c -f $zipFile -C (Join-Path $repo 'dist\SkyChat Relay') SKSE Docs `
    -C (Join-Path $repo 'plugin\dist') fomod
  if ($LASTEXITCODE -ne 0) { throw "tar.exe exited with code $LASTEXITCODE" }
  Write-Host "Zipped into: $zipFile"
}
