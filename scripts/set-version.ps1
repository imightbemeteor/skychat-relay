<#
.SYNOPSIS
    Changes the project's version everywhere it is written.
.DESCRIPTION
    The version is written in eight places in seven files, and all of them must agree. The script
    reads every place before it writes anything: if one is missing, or they disagree, it lists
    them and stops, and no file has changed. It only edits files. It does not build or commit.

    A new place goes in the list below.
    Works in Windows PowerShell 5.1 and PowerShell 7.
.PARAMETER Version
    The new version: three numbers, such as 0.4.0.
.PARAMETER Check
    Changes nothing, and fails unless every place has the same version. scripts/check.ps1 uses it.
.PARAMETER Root
    The folder to work on: this repo, unless you are trying the script on a copy.
.EXAMPLE
    powershell -NoProfile -ExecutionPolicy Bypass -File scripts/set-version.ps1 0.4.0
#>
[CmdletBinding(DefaultParameterSetName = 'Set')]
param(
  [Parameter(Mandatory, Position = 0, ParameterSetName = 'Set')]
  [ValidatePattern('\A(0|[1-9]\d*)(\.(0|[1-9]\d*)){2}\z')]
  [string]$Version,

  [Parameter(Mandatory, ParameterSetName = 'Check')]
  [switch]$Check,

  [string]$Root = ''
)

$ErrorActionPreference = 'Stop'

# Not the parameter's default: Windows PowerShell 5.1 has no $PSScriptRoot yet there when run with -File.
if (-not $Root) { $Root = Split-Path -Parent $PSScriptRoot }

# Each pattern must match exactly once in its file. <v> is the version.
$number = '(?<v>\d+\.\d+\.\d+)'
$places = @(
  @('claude-plugin\.claude-plugin\plugin.json', "(?m)^  `"version`": `"$number`""),
  @('claude-plugin\server\package.json', "(?m)^  `"version`": `"$number`""),
  @('claude-plugin\server\package-lock.json', "(?m)^  `"version`": `"$number`""),
  @('claude-plugin\server\package-lock.json', "`"packages`": \{\s*`"`": \{\s*`"name`": `"[^`"]*`",\s*`"version`": `"$number`""),
  @('claude-plugin\server\src\index.ts', "new Server\(\{ name: 'link', version: '$number' \}"),
  @('plugin\CMakeLists.txt', "project\(SkyChat VERSION $number "),
  @('plugin\vcpkg.json', "`"version-string`": `"$number`""),
  @('plugin\dist\fomod\info.xml', "<Version>$number</Version>")
)

$texts = @{}
$found = foreach ($place in $places) {
  $file, $pattern = $place
  $path = Join-Path $Root $file
  if (-not $texts.ContainsKey($path)) { $texts[$path] = [IO.File]::ReadAllText($path) }
  $hits = [regex]::Matches($texts[$path], $pattern)
  $text = if ($hits.Count -eq 1) { $hits[0].Groups['v'].Value } else { "expected in 1 place, found in $($hits.Count)" }
  [pscustomobject]@{ File = $file; Path = $path; Pattern = $pattern; Ok = $hits.Count -eq 1; Text = $text }
}

$versions = @($found | ForEach-Object { $_.Text } | Sort-Object -Unique)
if ($versions.Count -ne 1 -or @($found | Where-Object { -not $_.Ok }).Count -gt 0) {
  $list = ($found | ForEach-Object { "  $($_.File): $($_.Text)" }) -join "`n"
  throw "The version is not the same everywhere, so nothing was changed:`n$list"
}
$old = $versions[0]

if ($Check) {
  Write-Host "Version $old in all $($places.Count) places."
  exit 0
}
if ($old -eq $Version) {
  Write-Host "The version is already $Version."
  exit 0
}

foreach ($place in $found) {
  $group = [regex]::Match($texts[$place.Path], $place.Pattern).Groups['v']
  $texts[$place.Path] = $texts[$place.Path].Remove($group.Index, $group.Length).Insert($group.Index, $Version)
}
foreach ($path in $texts.Keys) {
  [IO.File]::WriteAllText($path, $texts[$path])  # UTF-8 without a BOM; line ends stay as they were
}
Write-Host "Version $old -> $Version in $($places.Count) places:"
$found | ForEach-Object { $_.File } | Sort-Object -Unique | ForEach-Object { Write-Host "  $_" }
# The committed bundle of the link server holds the version too.
Write-Host 'Now run: npm run bundle'
