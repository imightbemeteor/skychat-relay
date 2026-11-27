<#
.SYNOPSIS
  Starts a Claude Code session that is connected to the in-game chat (the gamechat channel).
.DESCRIPTION
  Runs `claude` from -ProjectDir with the gamechat MCP config and the development-channel flag.
  It sets GAMECHAT_ACTIVE=1 for that process only (the previous value is restored afterwards), so a
  gamechat server registered in a project's .mcp.json with "${GAMECHAT_ACTIVE:-0}" is active only
  in sessions started here.
  Claude Code shows a warning for that flag; you must accept it yourself.
  Use -WhatIf to print the command line without running it.
#>
[CmdletBinding(SupportsShouldProcess)]
param(
  [switch]$Resume,
  [switch]$Continue,
  [string]$ProjectDir = 'c:\repos\imightbemeteor\ns3-pbr-dev'
)

$ErrorActionPreference = 'Stop'

$mcpConfig = Join-Path $PSScriptRoot 'gamechat.mcp.json'
$serverEntry = Join-Path (Split-Path -Parent $PSScriptRoot) 'server\src\index.js'

if (-not (Test-Path -LiteralPath $mcpConfig)) {
  throw "MCP config not found: $mcpConfig"
}
if (-not (Test-Path -LiteralPath $serverEntry)) {
  throw "Channel server not found: $serverEntry. Is the repo checked out and complete?"
}
if (-not (Test-Path -LiteralPath $ProjectDir -PathType Container)) {
  throw "Project directory not found: $ProjectDir"
}

# gamechat.mcp.json holds an absolute path; make sure it points at this checkout's server.
$configured = $null
try {
  $configured = (Get-Content -Raw -LiteralPath $mcpConfig | ConvertFrom-Json).mcpServers.gamechat.args[0]
} catch {
  throw "Cannot read $mcpConfig : $($_.Exception.Message)"
}
if (-not $configured -or -not (Test-Path -LiteralPath $configured)) {
  throw "gamechat.mcp.json points at '$configured', which does not exist. Edit the path in $mcpConfig to $serverEntry."
}

$claudeArgs = @('--mcp-config', $mcpConfig, '--dangerously-load-development-channels', 'server:gamechat')
if ($Resume) { $claudeArgs += '--resume' }
if ($Continue) { $claudeArgs += '--continue' }

$commandLine = 'claude ' + (($claudeArgs | ForEach-Object { if ($_ -match '\s') { '"' + $_ + '"' } else { $_ } }) -join ' ')

if ($PSCmdlet.ShouldProcess($ProjectDir, "set GAMECHAT_ACTIVE=1, then run $commandLine")) {
  $previousActive = $env:GAMECHAT_ACTIVE
  Push-Location -LiteralPath $ProjectDir
  try {
    $env:GAMECHAT_ACTIVE = '1'
    & claude @claudeArgs
  } finally {
    # Restore what was there; assigning $null removes the variable.
    $env:GAMECHAT_ACTIVE = $previousActive
    Pop-Location
  }
}
