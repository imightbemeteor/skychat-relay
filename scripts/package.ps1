<#
.SYNOPSIS
    Packages the built ClaudeChat plugin as the loose mod "Claude Chat Relay" under dist/.
.DESCRIPTION
    Copies plugin/build/release/ClaudeChat.dll and plugin/dist/SKSE/Plugins/ClaudeChat.ini
    into dist/Claude Chat Relay/SKSE/Plugins/, and the licence files into its
    Docs/Claude Chat Relay/. It does not build (run scripts/build-plugin.ps1
    first) and does not install anything: copying the folder into a mod manager is up to you.
    Works in Windows PowerShell 5.1 and PowerShell 7.
.EXAMPLE
    powershell -NoProfile -File scripts/package.ps1
#>
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'

$repo = Split-Path -Parent $PSScriptRoot
$dll = Join-Path $repo 'plugin\build\release\ClaudeChat.dll'
$ini = Join-Path $repo 'plugin\dist\SKSE\Plugins\ClaudeChat.ini'
$fonts = Join-Path $repo 'plugin\dist\SKSE\Plugins\Fonts'
$outDir = Join-Path $repo 'dist\Claude Chat Relay\SKSE\Plugins'
$licences = @('LICENSE', 'LICENSE-EXCEPTIONS.md', 'THIRD-PARTY-NOTICES.txt')
$docsDir = Join-Path $repo 'dist\Claude Chat Relay\Docs\Claude Chat Relay'

if (-not (Test-Path -LiteralPath $dll)) {
  throw "ClaudeChat.dll has not been built: $dll is missing. Run scripts\build-plugin.ps1 first."
}
if (-not (Test-Path -LiteralPath $ini)) {
  throw "ClaudeChat.ini is missing: $ini"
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

Write-Host "Packaged into: $(Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $outDir)))\Claude Chat Relay"
$files = @('ClaudeChat.dll', 'ClaudeChat.ini') + @(Get-ChildItem -LiteralPath (Join-Path $outDir 'Fonts') -File -Recurse | ForEach-Object { $_.FullName.Substring($outDir.Length + 1) })
foreach ($name in $files) {
  $path = Join-Path $outDir $name
  $hash = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
  '{0}  {1,9} bytes  SHA256 {2}' -f $name, (Get-Item -LiteralPath $path).Length, $hash | Write-Host
}
