<#
.SYNOPSIS
    Regression test: closing the RT64 game window must shut down without a native crash.

.DESCRIPTION
    Drives the player-facing quit path exactly: launches the real windowed binary,
    posts WM_CLOSE to the SDL window, and waits for the coordinated shutdown to
    finish. The headless coordinated-shutdown test does not exercise RT64, the
    SDL window, controller teardown, or the audio device.

    Asserts that the close was consumed, the guest threads joined, the boot
    summary was reached, and the process exited with status 0. Requires an
    interactive Windows desktop, the ROM, and the built executable; exits 77
    when the window cannot be created.

.EXAMPLE
    powershell -NoProfile -ExecutionPolicy Bypass -File tests/test_window_close_shutdown.ps1 `
        -Exe build/aerogauge_modern.exe -RepoRoot .
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Exe,
    [Parameter(Mandatory = $true)][string]$RepoRoot,
    [int]$Iterations = 1,
    [int]$CloseAfterMs = 5000,
    [int]$ExitTimeoutMs = 45000
)

$ErrorActionPreference = 'Stop'
$Exe = (Resolve-Path $Exe).Path
$RepoRoot = (Resolve-Path $RepoRoot).Path
$rom = Join-Path $RepoRoot 'AeroGauge (USA).z64'
if (-not (Test-Path $rom)) {
    Write-Host 'SKIP: ROM is absent'
    exit 77
}

Add-Type @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class AeroWindowCloseTest {
    private delegate bool EnumWindowsProc(IntPtr hwnd, IntPtr lParam);
    [DllImport("user32.dll")] private static extern bool EnumWindows(EnumWindowsProc callback, IntPtr lParam);
    [DllImport("user32.dll")] private static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint processId);
    [DllImport("user32.dll")] private static extern bool IsWindowVisible(IntPtr hwnd);
    [DllImport("user32.dll")] private static extern int GetWindowTextLength(IntPtr hwnd);
    [DllImport("user32.dll")] private static extern int GetWindowText(IntPtr hwnd, StringBuilder text, int count);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hwnd, uint msg, IntPtr wParam, IntPtr lParam);

    public static IntPtr FindWindowForProcess(uint targetProcessId) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((hwnd, lParam) => {
            uint processId;
            GetWindowThreadProcessId(hwnd, out processId);
            if ((processId == targetProcessId) && IsWindowVisible(hwnd)) {
                StringBuilder text = new StringBuilder(GetWindowTextLength(hwnd) + 1);
                GetWindowText(hwnd, text, text.Capacity);
                if (text.ToString() == "AeroGauge") {
                    found = hwnd;
                    return false;
                }
            }
            return true;
        }, IntPtr.Zero);
        return found;
    }
}
'@

function Invoke-CloseRun {
    param([int]$Index)

    $data = Join-Path $env:TEMP ("aero_window_close_data_{0}_{1}" -f $PID, $Index)
    $logs = Join-Path $env:TEMP ("aero_window_close_logs_{0}_{1}" -f $PID, $Index)
    Remove-Item $data, $logs -Recurse -Force -ErrorAction SilentlyContinue
    New-Item -ItemType Directory -Path $data, $logs -Force | Out-Null
    '{}' | Set-Content -Path (Join-Path $data 'graphics.json') -Encoding utf8

    $arguments = '--rom "{0}" --data "{1}"' -f $rom, $data
    $startInfo = [System.Diagnostics.ProcessStartInfo]::new()
    $startInfo.FileName = $Exe
    $startInfo.Arguments = $arguments
    $startInfo.WorkingDirectory = $RepoRoot
    $startInfo.UseShellExecute = $false
    $startInfo.RedirectStandardError = $true
    $startInfo.RedirectStandardOutput = $true
    $p = [System.Diagnostics.Process]::Start($startInfo)
    $stderrTask = $p.StandardError.ReadToEndAsync()
    $stdoutTask = $p.StandardOutput.ReadToEndAsync()

    try {
        $hwnd = [IntPtr]::Zero
        $deadline = (Get-Date).AddSeconds(30)
        while ((Get-Date) -lt $deadline) {
            $hwnd = [AeroWindowCloseTest]::FindWindowForProcess([uint32]$p.Id)
            if ($hwnd -ne [IntPtr]::Zero) { break }
            if ($p.HasExited) { break }
            Start-Sleep -Milliseconds 200
        }
        if ($hwnd -eq [IntPtr]::Zero) {
            Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
            return [pscustomobject]@{ Skipped = $true; ExitCode = 0; Log = ''; Reason = 'no SDL window appeared' }
        }

        Start-Sleep -Milliseconds $CloseAfterMs
        if (-not [AeroWindowCloseTest]::PostMessage($hwnd, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)) {
            Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
            return [pscustomobject]@{ Skipped = $false; ExitCode = -1; Log = ''; Reason = 'PostMessage(WM_CLOSE) failed' }
        }

        $exited = $p.WaitForExit($ExitTimeoutMs)
        if (-not $exited) {
            Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
            $p.WaitForExit()
        }
        $exitCode = $p.ExitCode
        $log = $stderrTask.GetAwaiter().GetResult()
        if ($log -eq $null) { $log = '' }
        return [pscustomobject]@{ Skipped = $false; TimedOut = (-not $exited); ExitCode = $exitCode; Log = $log; Reason = '' }
    }
    finally {
        if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }
        try { $stdoutTask.Wait(1000) | Out-Null } catch {}
        $p.Dispose()
        Remove-Item $data, $logs -Recurse -Force -ErrorAction SilentlyContinue
    }
}

$failures = @()
for ($i = 1; $i -le $Iterations; ++$i) {
    $r = Invoke-CloseRun -Index $i
    if ($r.Skipped) {
        Write-Host "SKIP: $($r.Reason) (interactive desktop or graphics device unavailable)"
        exit 77
    }
    $problems = @()
    if ($r.TimedOut) { $problems += "process did not exit within $ExitTimeoutMs ms" }
    if ($r.ExitCode -ne 0) { $problems += "exit status $($r.ExitCode)" }
    if (-not $r.Log.Contains('[probe] window closed; quitting')) { $problems += 'window-close marker missing' }
    if (-not $r.Log.Contains('[shutdown] guest threads joined')) { $problems += 'guest-thread join marker missing' }
    if (-not $r.Log.Contains('[probe] boot summary')) { $problems += 'boot summary missing' }
    if ($r.Log.Contains('NATIVE CRASH')) { $problems += 'native crash report emitted' }
    if ($problems.Count -gt 0) {
        $failures += "iteration ${i}: $($problems -join '; ')"
        Write-Host "--- failing iteration $i stderr ---"
        Write-Host $r.Log
        break
    }
}

if ($failures.Count -eq 0) {
    Write-Host "PASS: WM_CLOSE completed the windowed coordinated shutdown ($Iterations iteration(s))"
    exit 0
}
Write-Host "FAIL: $($failures -join '; ')"
exit 1
