param(
    [string]$Exe = ""
)
$ErrorActionPreference = "Stop"
$repo = Split-Path $PSScriptRoot -Parent
if ($Exe -eq "") { $Exe = Join-Path $repo "build\aerogauge_modern.exe" }
$rom  = Join-Path $repo "AeroGauge (USA).z64"
if (-not (Test-Path $Exe) -or (-not (Test-Path $rom))) {
    Write-Host "SKIP: needs $Exe and the ROM"
    exit 77
}

Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class HotkeyTest {
    [DllImport("user32.dll")] public static extern IntPtr FindWindow(string cls, string title);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint pid);
    [DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
    [DllImport("user32.dll")] public static extern bool AttachThreadInput(uint a, uint b, bool attach);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern IntPtr SetFocus(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr hwnd, int cmd);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
    public static bool ForceFocus(IntPtr hwnd) {
        uint pid; uint tid = GetWindowThreadProcessId(hwnd, out pid);
        uint my = GetCurrentThreadId();
        AttachThreadInput(my, tid, true);
        ShowWindow(hwnd, 9);
        SetForegroundWindow(hwnd);
        SetFocus(hwnd);
        AttachThreadInput(my, tid, false);
        System.Threading.Thread.Sleep(400);
        return GetForegroundWindow() == hwnd;
    }
    public static void HoldKey(byte vk, byte scan) {
        keybd_event(vk, scan, 0, UIntPtr.Zero);
        System.Threading.Thread.Sleep(350);
        keybd_event(vk, scan, 2, UIntPtr.Zero); // KEYEVENTF_KEYUP
    }
}
'@

$tmp   = [System.IO.Path]::GetTempPath()
$log   = Join-Path $tmp "aero_test_hotkey.log"
$state = Join-Path $tmp "aero_test_hotkey.astate"
Remove-Item $log, $state -ErrorAction SilentlyContinue

$env:AERO_STATE_FILE = $state
$p = Start-Process -FilePath $Exe -ArgumentList "`"$rom`"" -WorkingDirectory $repo `
     -RedirectStandardError $log -PassThru
Remove-Item Env:AERO_STATE_FILE -ErrorAction SilentlyContinue

function Cleanup { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }

$hwnd = [IntPtr]::Zero
$deadline = (Get-Date).AddSeconds(30)
while ((Get-Date) -lt $deadline) {
    $hwnd = [HotkeyTest]::FindWindow("SDL_app", "AeroGauge")
    if ($hwnd -ne [IntPtr]::Zero) { break }
    if ($p.HasExited) { Write-Host "FAIL: game exited during boot; log: $log"; exit 1 }
    Start-Sleep -Milliseconds 500
}
if ($hwnd -eq [IntPtr]::Zero) {
    Cleanup; Write-Host "SKIP: no game window appeared (headless environment?)"; exit 77
}
Start-Sleep -Seconds 3

if (-not [HotkeyTest]::ForceFocus($hwnd)) {
    Cleanup; Write-Host "SKIP: could not acquire keyboard focus for the game window"; exit 77
}
[HotkeyTest]::HoldKey(0x76, 0x41)

$deadline = (Get-Date).AddSeconds(5)
$acked = $false
while ((Get-Date) -lt $deadline) {
    if (Select-String -Path $log -Pattern "\[savestate\] F7: save requested" -Quiet -ErrorAction SilentlyContinue) {
        $acked = $true; break
    }
    Start-Sleep -Milliseconds 250
}
if (-not $acked) {
    Cleanup
    Write-Host "FAIL: F7 produced no immediate '[savestate] F7: save requested' acknowledgement; log: $log"
    exit 1
}

$deadline = (Get-Date).AddSeconds(60)
$saved = $false
while ((Get-Date) -lt $deadline) {
    if (Select-String -Path $log -Pattern "\[savestate\] saved" -Quiet -ErrorAction SilentlyContinue) {
        $saved = $true; break
    }
    if ($p.HasExited) { break }
    Start-Sleep -Milliseconds 500
}
Cleanup
if (-not $saved) {
    Write-Host "FAIL: F7 request never fired a save on a settled frame; log: $log"
    exit 1
}
if (-not (Test-Path $state)) {
    Write-Host "FAIL: save log line appeared but $state was not written"
    exit 1
}
Remove-Item $state -ErrorAction SilentlyContinue
Write-Host "PASS: F7 acknowledged immediately and saved on the next settled frame"
exit 0
