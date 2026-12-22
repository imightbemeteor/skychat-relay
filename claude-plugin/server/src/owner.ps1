# Prints one JSON line saying which process serves a named pipe: {"pid":N,"exe":"<full path>"}, or
# {"error":"<what failed>","code":<Windows error>}. It opens the pipe as a client for a moment to ask
# Windows for the server's process id, and sends nothing.
param([Parameter(Mandatory = $true)][string]$Pipe)
$ErrorActionPreference = 'Stop'

function Write-Result($object) { [Console]::Out.WriteLine(($object | ConvertTo-Json -Compress)) }

try {
    Add-Type -Namespace ClaudeChat -Name PipeOwner -MemberDefinition @'
[DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
public static extern Microsoft.Win32.SafeHandles.SafeFileHandle CreateFileW(string name, uint access, uint share, IntPtr security, uint disposition, uint flags, IntPtr template);
[DllImport("kernel32.dll", SetLastError = true)]
public static extern bool GetNamedPipeServerProcessId(Microsoft.Win32.SafeHandles.SafeFileHandle pipe, out uint pid);
'@
    # GENERIC_READ, OPEN_EXISTING, SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION (the server may not act as us).
    $handle = [ClaudeChat.PipeOwner]::CreateFileW($Pipe, [uint32]2147483648, 0, [IntPtr]::Zero, 3, 0x00110000, [IntPtr]::Zero)
    if ($handle.IsInvalid) {
        Write-Result @{ error = 'open'; code = [Runtime.InteropServices.Marshal]::GetLastWin32Error() }
        exit 0
    }
    try {
        [uint32]$processId = 0
        if (-not [ClaudeChat.PipeOwner]::GetNamedPipeServerProcessId($handle, [ref]$processId)) {
            Write-Result @{ error = 'server-pid'; code = [Runtime.InteropServices.Marshal]::GetLastWin32Error() }
            exit 0
        }
    } finally {
        $handle.Dispose()
    }
    $exe = [Diagnostics.Process]::GetProcessById([int]$processId).MainModule.FileName
    Write-Result @{ pid = [int]$processId; exe = $exe }
} catch {
    Write-Result @{ error = "$($_.Exception.Message)"; code = 0 }
}
