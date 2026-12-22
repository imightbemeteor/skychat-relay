# Shared by check.ps1 and format.ps1, which dot-source it: finding and running the lint and format tools.

$toolsRepo = Split-Path -Parent $PSScriptRoot

function Get-ClangTool([string]$Name) {
  $path = Join-Path 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\Llvm\x64\bin' $Name
  if (-not (Test-Path -LiteralPath $path)) {
    throw "Missing $path. Add 'C++ Clang tools for Windows' in the Visual Studio Installer."
  }
  return $path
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
