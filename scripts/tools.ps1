# Shared by the other scripts, which dot-source it: finding and running the build, lint and format tools.

$toolsRepo = Split-Path -Parent $PSScriptRoot

# The folder of a Visual Studio 2022 install, of any edition, that has every file in $Needs (paths relative
# to it). Newer versions are passed over: the build is only known to work with 2022. $Hint says what to install.
function Get-VsRoot([string[]]$Needs, [string]$Hint) {
  $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
  $roots = @()
  if (Test-Path -LiteralPath $vswhere) {
    $roots = @(& $vswhere -products * -version '[17.0,18.0)' -property installationPath | Where-Object { $_ })
  }
  if ($roots.Count -eq 0) {
    throw "Visual Studio 2022 was not found. Install it (Build Tools, Community or another edition) with $Hint."
  }
  $problems = @()
  foreach ($root in $roots) {
    $missing = @($Needs | Where-Object { -not (Test-Path -LiteralPath (Join-Path $root $_)) })
    if ($missing.Count -eq 0) { return $root }
    $problems += "  $root lacks $($missing -join ', ')"
  }
  throw "No Visual Studio 2022 install has everything needed. Add $Hint in the Visual Studio Installer.`n$($problems -join "`n")"
}

function Get-ClangTool([string]$Name) {
  $file = "VC\Tools\Llvm\x64\bin\$Name"
  return Join-Path (Get-VsRoot @($file) "'C++ Clang tools for Windows'") $file
}

# Our own PowerShell files, by full path.
function Get-PowerShellFile {
  Get-ChildItem -Path (Join-Path $toolsRepo 'scripts\*.ps1'), (Join-Path $toolsRepo 'claude-plugin\server\src\*.ps1') |
    ForEach-Object { $_.FullName }
}

# Loads PSScriptAnalyzer from .tools (ignored by git), downloading this exact version the first time.
# It is not installed for the user. The lock keeps two checks from downloading it at once.
function Import-ScriptAnalyzer {
  $version = '1.25.0'
  $sha256 = '14E634C828EB98EFB9F40B2918BA90F139ED5ECCDF663A2A747736D996995D60'
  $dir = Join-Path $toolsRepo ".tools\PSScriptAnalyzer\$version"
  $manifest = Join-Path $dir 'PSScriptAnalyzer.psd1'
  $lock = New-Object Threading.Mutex($false, 'ClaudeChat.PSScriptAnalyzer')
  $null = $lock.WaitOne()
  try {
    if (-not (Test-Path -LiteralPath $manifest)) {
      New-Item -ItemType Directory -Force -Path $dir | Out-Null
      $zip = "$dir.zip"
      $ProgressPreference = 'SilentlyContinue'  # the progress bar makes 5.1's download very slow
      [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
      Invoke-WebRequest -UseBasicParsing -Uri "https://www.powershellgallery.com/api/v2/package/PSScriptAnalyzer/$version" -OutFile $zip
      $actual = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash
      if ($actual -ne $sha256) { throw "PSScriptAnalyzer $version has an unexpected SHA256: $actual" }
      Expand-Archive -LiteralPath $zip -DestinationPath $dir -Force
      Remove-Item -LiteralPath $zip
    }
  } finally {
    $lock.ReleaseMutex()
    $lock.Dispose()
  }
  Import-Module $manifest -Scope Global
}

# Runs npm in a folder and throws if it fails.
function Invoke-Npm([string]$Folder, [string[]]$Arguments) {
  if (-not (Test-Path -LiteralPath (Join-Path $Folder 'node_modules'))) { throw "Run npm install in $Folder first." }
  $saved = $ErrorActionPreference
  $ErrorActionPreference = 'Continue'  # npm writes to stderr even when all is well
  Push-Location -LiteralPath $Folder
  try {
    & npm.cmd @Arguments
    $code = $LASTEXITCODE
  } finally {
    Pop-Location
    $ErrorActionPreference = $saved
  }
  if ($code -ne 0) { throw "npm $($Arguments -join ' ') failed in $Folder (exit code $code)" }
}
