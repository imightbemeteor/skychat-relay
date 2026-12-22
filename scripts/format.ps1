<#
.SYNOPSIS
  Formats all our code: C++ with clang-format, JavaScript and JSON with Prettier, PowerShell with PSScriptAnalyzer.
.DESCRIPTION
  Everything is indented with 2 spaces. The settings are in plugin/.clang-format, .prettierrc.json and
  PSScriptAnalyzerSettings.psd1. Needs `npm install` to have been run in the repo's root.
  Works in Windows PowerShell 5.1 and PowerShell 7.
.PARAMETER Check
  Changes nothing; lists the files that are not formatted and fails if there are any.
.EXAMPLE
  powershell -NoProfile -ExecutionPolicy Bypass -File scripts/format.ps1
#>
[CmdletBinding()]
param(
  [switch]$Check
)

$ErrorActionPreference = 'Stop'

. (Join-Path $PSScriptRoot 'tools.ps1')

$repo = Split-Path -Parent $PSScriptRoot
$bad = @()

$clangFormat = Get-ClangTool 'clang-format.exe'
$cpp = @(Get-ChildItem -Path (Join-Path $repo 'plugin\src\*'), (Join-Path $repo 'plugin\test\*') -Include *.cpp, *.h |
    ForEach-Object { $_.FullName })
if ($Check) {
  $ErrorActionPreference = 'Continue'  # clang-format reports on stderr
  $report = @(& $clangFormat --dry-run -Werror @cpp 2>&1 | ForEach-Object { "$_" })
  if ($LASTEXITCODE -ne 0) {
    $bad += @($report | Select-String '^(.+?\.(cpp|h)):\d+' | ForEach-Object { $_.Matches[0].Groups[1].Value } | Sort-Object -Unique)
    if ($bad.Count -eq 0) { $bad += "clang-format failed: $report" }
  }
  $ErrorActionPreference = 'Stop'
} else {
  & $clangFormat -i @cpp
  if ($LASTEXITCODE -ne 0) { throw "clang-format failed (exit code $LASTEXITCODE)" }
}

Import-ScriptAnalyzer
$settings = Join-Path $repo 'PSScriptAnalyzerSettings.psd1'
foreach ($file in Get-PowerShellFile) {
  $text = [IO.File]::ReadAllText($file)
  $formatted = Invoke-Formatter -ScriptDefinition $text -Settings $settings
  if ($formatted -ceq $text) { continue }
  if ($Check) { $bad += $file } else { [IO.File]::WriteAllText($file, $formatted) }
}

try {
  Invoke-Npm $repo @('run', $(if ($Check) { 'format:check' } else { 'format' }))
} catch {
  $bad += "$_"
}

if ($bad.Count -gt 0) {
  $bad | Write-Host
  throw 'Not formatted. Run scripts/format.ps1.'
}
