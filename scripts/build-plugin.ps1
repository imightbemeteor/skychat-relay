<#
.SYNOPSIS
    Configures and builds the ClaudeChat SKSE plugin (Release x64, VS 2022).
.DESCRIPTION
    Loads the Visual Studio 2022 Build Tools developer environment, then runs CMake
    (configure preset "release") with the VS-bundled vcpkg in manifest mode. CMake,
    Ninja and vcpkg are called by full path; none of them needs to be on PATH.
    Output: plugin/build/release/ClaudeChat.dll.
    Works in Windows PowerShell 5.1 and PowerShell 7.

    Keep the checkout path short: a long checkout path breaks the CommonLibSSE
    build. If yours is long, clone into a short folder or map one with `subst`,
    e.g. `subst X: C:\long\path\ingame-claude-chat`, and build from X:.
.PARAMETER Test
    Also builds the Catch2 test executable and runs ctest.
.PARAMETER Analyze
    Instead builds the plugin with MSVC's static analysis (/analyze), in
    plugin/build/analyze; any warning fails the build. scripts/check.ps1 uses it.
.EXAMPLE
    powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build-plugin.ps1 -Test
#>
[CmdletBinding()]
param(
    [switch]$Test,
    [switch]$Analyze
)

$ErrorActionPreference = 'Stop'

$vsRoot    = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools'
$vsDevCmd  = Join-Path $vsRoot 'Common7\Tools\VsDevCmd.bat'
$cmakeBin  = Join-Path $vsRoot 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin'
$cmake     = Join-Path $cmakeBin 'cmake.exe'
$ctest     = Join-Path $cmakeBin 'ctest.exe'
$ninja     = Join-Path $vsRoot 'Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'
$vcpkgRoot = Join-Path $vsRoot 'VC\vcpkg'
$vcpkg     = Join-Path $vcpkgRoot 'vcpkg.exe'

foreach ($tool in @($vsDevCmd, $cmake, $ctest, $ninja, $vcpkg)) {
    if (-not (Test-Path -LiteralPath $tool)) {
        throw "Missing build tool: $tool"
    }
}

$pluginDir = Join-Path (Split-Path -Parent $PSScriptRoot) 'plugin'

# Native tools report failure through their exit code. Under Windows PowerShell 5.1
# with $ErrorActionPreference = 'Stop', a line they write to stderr can become a
# terminating error even when they exit 0, so the preference is relaxed around the
# call and only $LASTEXITCODE decides.
function Invoke-Checked {
    param([string]$Exe, [string[]]$Arguments)
    Write-Host "> $Exe $($Arguments -join ' ')"
    $saved = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        & $Exe @Arguments
        $code = $LASTEXITCODE
    }
    finally {
        $ErrorActionPreference = $saved
    }
    if ($code -ne 0) {
        throw "$Exe exited with code $code"
    }
}

# Import the VS 2022 x64 developer environment (cl.exe, link.exe, rc.exe, the
# Windows SDK) into this process. VsDevCmd's own chatter is discarded; only the
# resulting `set` dump is parsed.
$ErrorActionPreference = 'Continue'
$envDump = & cmd.exe /d /c "call `"$vsDevCmd`" -arch=x64 -host_arch=x64 -no_logo >nul 2>&1 && set"
$envCode = $LASTEXITCODE
$ErrorActionPreference = 'Stop'
if ($envCode -ne 0) {
    throw "VsDevCmd.bat failed with code $envCode"
}
foreach ($line in $envDump) {
    $eq = $line.IndexOf('=')
    if ($eq -gt 0) {
        [Environment]::SetEnvironmentVariable($line.Substring(0, $eq), $line.Substring($eq + 1), 'Process')
    }
}
if (-not $env:VCToolsInstallDir -or -not $env:VCToolsInstallDir.StartsWith($vsRoot)) {
    throw "VsDevCmd did not load the VS 2022 toolset (VCToolsInstallDir=$env:VCToolsInstallDir)"
}

# The presets read the vcpkg toolchain file from VCPKG_ROOT; the toolchain then
# runs $env:VCPKG_ROOT\vcpkg.exe.
$env:VCPKG_ROOT = $vcpkgRoot

Push-Location $pluginDir
try {
    if ($Analyze) {
        Invoke-Checked $cmake @('--preset', 'analyze', "-DCMAKE_MAKE_PROGRAM=$ninja")
        Invoke-Checked $cmake @('--build', '--preset', 'analyze')
        return
    }

    Invoke-Checked $cmake @('--preset', 'release', "-DCMAKE_MAKE_PROGRAM=$ninja")

    if ($Test) {
        Invoke-Checked $cmake @('--build', '--preset', 'release')
        Invoke-Checked $ctest @('--preset', 'release')
    }
    else {
        Invoke-Checked $cmake @('--build', '--preset', 'release', '--target', 'ClaudeChat')
    }
}
finally {
    Pop-Location
}

$dll = Join-Path $pluginDir 'build\release\ClaudeChat.dll'
if (-not (Test-Path -LiteralPath $dll)) {
    throw "Build finished but $dll is missing"
}
Write-Host "Built $dll"
