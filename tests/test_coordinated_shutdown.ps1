[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Exe,
    [Parameter(Mandatory = $true)][string]$RepoRoot
)

$ErrorActionPreference = 'Stop'
$Exe = (Resolve-Path $Exe).Path
$RepoRoot = (Resolve-Path $RepoRoot).Path

$env:AERO_MODERN_MAX_VIS = '100000'
$env:AERO_HEADLESS = '1'
$env:AERO_QUIT_AFTER_MS = '4000'
$env:AERO_SHUTDOWN_JOIN_MS = '5000'

$envChild = Join-Path $env:TEMP ("aero_shutdown_test_gfx_{0}.json" -f $PID)
'{}' | Set-Content -Path $envChild -Encoding utf8

$ps = [System.Diagnostics.ProcessStartInfo]::new()
$ps.FileName = $Exe
$ps.WorkingDirectory = $RepoRoot
$ps.UseShellExecute = $false
$ps.RedirectStandardError = $true
$ps.RedirectStandardOutput = $true
$ps.EnvironmentVariables['AERO_GRAPHICS_CONFIG'] = $envChild
$ps.EnvironmentVariables['AERO_MODERN_MAX_VIS'] = '100000'
$ps.EnvironmentVariables['AERO_HEADLESS'] = '1'
$ps.EnvironmentVariables['AERO_QUIT_AFTER_MS'] = '4000'
$ps.EnvironmentVariables['AERO_SHUTDOWN_JOIN_MS'] = '5000'

$p = [System.Diagnostics.Process]::Start($ps)
$exitedCleanly = $p.WaitForExit(120000)
if (-not $exitedCleanly) { $p.Kill(); $p.WaitForExit() }
$log = ($p.StandardError.ReadToEnd()) -as [string]
if ($log -eq $null) { $log = '' }
$exitCode = $p.ExitCode
$p.Dispose()
Remove-Item $envChild -ErrorAction SilentlyContinue

$failures = 0

if (-not $exitedCleanly) {
    Write-Host "FAIL: the game did not exit within 120 s (the coordinated quit should stop it)"
    $failures++
}

if (-not $log.Contains('[probe] FIRST VI retrace')) {
    Write-Host "FAIL: the run never reached the game (the VI retrace marker is missing)"
    $failures++
}

if (-not $log.Contains('[shutdown] guest threads joined')) {
    Write-Host "FAIL: the coordinated shutdown did not join the guest threads"
    $failures++
}

if (-not $log.Contains('[probe] boot summary')) {
    Write-Host "FAIL: the coordinated shutdown did not reach the boot summary"
    $failures++
}

if ($log.Contains('NATIVE CRASH')) {
    Write-Host "FAIL: the coordinated shutdown produced a native crash report"
    $failures++
}

if ($exitCode -ne 0) {
    Write-Host "FAIL: exit status $exitCode (expected 0)"
    $failures++
}

if ($failures -eq 0) {
    Write-Host "PASS: the coordinated shutdown joined every guest thread and exited cleanly"
    exit 0
}

Write-Host "--- captured stderr ---"
Write-Host $log
exit 1
