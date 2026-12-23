<#
.SYNOPSIS
    Runs every check: the version, the bundle, formatting, linters, both test suites, npm audit and MSVC /analyze.
.DESCRIPTION
    Run it before a release. It changes no source file, and exits 1 if any check fails.

    Checks that do not depend on each other run at the same time, in two rounds: that the
    version is the same everywhere (scripts/set-version.ps1 sets it), that the committed bundle
    of the link server matches its source (npm run bundle builds it), formatting
    (scripts/format.ps1 fixes it), TypeScript's type check, ESLint, PSScriptAnalyzer, the C++
    build with its tests, the link server's tests with their coverage limits, and npm audit;
    then clang-tidy and /analyze, which need that build. Each check's full output goes to
    plugin/build/check/<name>.log, and a failed check's last lines are shown.

    clang cannot parse all of CommonLibSSE, so in the files that include it (main, Link,
    Window and the like) clang-tidy sees only part of the code. Its parse errors there are
    ignored; /analyze, which uses the real compiler, covers those files.

    npm audit needs the network. Needs `npm install` to have been run
    in the repo's root and in claude-plugin/server.
    Works in Windows PowerShell 5.1 and PowerShell 7.
.EXAMPLE
    powershell -NoProfile -ExecutionPolicy Bypass -File scripts/check.ps1
#>
[CmdletBinding()]
param(
  # Internal: runs only this check, in this process.
  [ValidateSet('', 'version', 'bundle', 'format', 'typecheck', 'ts-lint', 'ps-lint', 'cpp-tests', 'server-tests', 'npm-audit', 'clang-tidy', 'analyze')]
  [string]$Only = ''
)

$ErrorActionPreference = 'Stop'

$rounds = @(
  @('version', 'bundle', 'format', 'typecheck', 'ts-lint', 'ps-lint', 'cpp-tests', 'server-tests', 'npm-audit'),
  @('clang-tidy', 'analyze')
)

. (Join-Path $PSScriptRoot 'tools.ps1')

$repo = Split-Path -Parent $PSScriptRoot
$pluginDir = Join-Path $repo 'plugin'
$server = Join-Path $repo 'claude-plugin\server'
$logDir = Join-Path $pluginDir 'build\check'
$build = Join-Path $PSScriptRoot 'build-plugin.ps1'
$powershell = (Get-Process -Id $PID).Path

function Invoke-ClangTidy {
  $tidy = Get-ClangTool 'clang-tidy.exe'

  # clang cannot read MSVC's precompiled header, so it gets a copy of the build database
  # without the flags that use it. /FI stays: it includes the same header as text.
  $dbDir = Join-Path $logDir 'clang-db'
  New-Item -ItemType Directory -Force -Path $dbDir | Out-Null
  $source = [IO.File]::ReadAllText((Join-Path $pluginDir 'build\release\compile_commands.json'))
  $entries = $source | ConvertFrom-Json
  foreach ($entry in $entries) {
    $entry.command = $entry.command -replace '\s[/-](Yu|Yc|Fp)("[^"]*"|\S)+', ''
  }
  [IO.File]::WriteAllText((Join-Path $dbDir 'compile_commands.json'), (ConvertTo-Json @($entries) -Depth 5))

  # A few at a time: a file that includes CommonLibSSE takes about 1 GB.
  $limit = [Math]::Max(1, [Math]::Min(6, [int]([Environment]::ProcessorCount / 2)))
  $queue = New-Object Collections.Queue
  Get-ChildItem -LiteralPath (Join-Path $pluginDir 'src') -Filter *.cpp | Sort-Object Length -Descending |
    ForEach-Object { $queue.Enqueue($_) }
  $running = @()
  $done = @()
  while ($queue.Count -gt 0 -or $running.Count -gt 0) {
    while ($queue.Count -gt 0 -and $running.Count -lt $limit) {
      $file = $queue.Dequeue()
      $out = Join-Path $dbDir "$($file.BaseName).txt"
      $process = Start-Process -FilePath $tidy -NoNewWindow -PassThru -RedirectStandardOutput $out `
        -RedirectStandardError "$out.err" -ArgumentList "--quiet -p `"$dbDir`" `"$($file.FullName)`""
      $null = $process.Handle  # without this, 5.1 loses the exit code
      $running += [pscustomobject]@{ File = $file; Out = $out; Process = $process }
    }
    $done += @($running | Where-Object { $_.Process.HasExited })
    $running = @($running | Where-Object { -not $_.Process.HasExited })
    Start-Sleep -Milliseconds 100
  }

  $findings = @()
  foreach ($item in $done) {
    $lines = @(Get-Content -LiteralPath $item.Out)
    $own = @($lines | Where-Object { $_ -match '[\\/]plugin[\\/]src[\\/].*: (warning|error): ' })
    $parse = @($lines | Where-Object { $_ -match ': error: ' })
    $findings += $own
    if ($item.Process.ExitCode -ne 0 -and $parse.Count -eq 0) {
      throw "clang-tidy failed on $($item.File.Name) (exit code $($item.Process.ExitCode)): $(Get-Content -LiteralPath "$($item.Out).err" -Raw)"
    }
    $note = if ($parse.Count -gt $own.Count) { ' (partly read: clang cannot parse a library header)' } else { '' }
    Write-Host "$($item.File.Name): $($own.Count) finding(s)$note"
  }
  $findings = @($findings | Sort-Object -Unique)
  $findings | Write-Host
  if ($findings.Count -gt 0) { throw "clang-tidy: $($findings.Count) finding(s)" }
}

if ($Only) {
  switch ($Only) {
    'cpp-tests' { & $build -Test }
    'analyze' { & $build -Analyze }
    'clang-tidy' { Invoke-ClangTidy }
    'version' { & (Join-Path $PSScriptRoot 'set-version.ps1') -Check }
    'bundle' { Invoke-Npm $repo @('run', 'bundle:check') }
    'format' { & (Join-Path $PSScriptRoot 'format.ps1') -Check }
    'ps-lint' {
      Import-ScriptAnalyzer
      $settings = Join-Path $repo 'PSScriptAnalyzerSettings.psd1'
      $found = @(Get-PowerShellFile | ForEach-Object { Invoke-ScriptAnalyzer -Path $_ -Settings $settings })
      $found | ForEach-Object { Write-Host "$($_.ScriptPath):$($_.Line): $($_.RuleName): $($_.Message)" }
      if ($found.Count -gt 0) { throw "PSScriptAnalyzer: $($found.Count) finding(s)" }
    }
    'typecheck' { Invoke-Npm $repo @('run', 'typecheck') }
    'ts-lint' { Invoke-Npm $repo @('run', 'lint') }
    'server-tests' { Invoke-Npm $server @('run', 'coverage') }
    'npm-audit' {
      Invoke-Npm $server @('audit')
      Invoke-Npm $repo @('audit')
    }
  }
  exit 0
}

New-Item -ItemType Directory -Force -Path $logDir | Out-Null
$failed = @()
foreach ($round in $rounds) {
  if ($failed -contains 'cpp-tests') {
    Write-Host 'SKIP  clang-tidy, analyze (the build or its tests failed)'
    break
  }
  Write-Host "Running $($round -join ', ')..."
  $jobs = foreach ($name in $round) {
    $log = Join-Path $logDir "$name.log"
    $process = Start-Process -FilePath $powershell -NoNewWindow -PassThru -RedirectStandardOutput $log `
      -RedirectStandardError "$log.err" `
      -ArgumentList "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Only $name"
    $null = $process.Handle
    [pscustomobject]@{ Name = $name; Log = $log; Process = $process }
  }
  foreach ($job in $jobs) {
    $job.Process.WaitForExit()
    $seconds = [int]($job.Process.ExitTime - $job.Process.StartTime).TotalSeconds
    if ($job.Process.ExitCode -eq 0) {
      Write-Host "PASS  $($job.Name) ($seconds s)"
      continue
    }
    $failed += $job.Name
    Write-Host "FAIL  $($job.Name) ($seconds s); full output: $($job.Log)"
    Get-Content -LiteralPath $job.Log -Tail 25 | Write-Host
    Get-Content -LiteralPath "$($job.Log).err" -Tail 10 | Write-Host
  }
}

if ($failed.Count -gt 0) {
  Write-Host "Failed: $($failed -join ', ')"
  exit 1
}
Write-Host 'All checks passed.'
