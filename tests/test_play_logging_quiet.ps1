[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Exe,
    [Parameter(Mandatory = $true)][string]$RepoRoot
)

$ErrorActionPreference = 'Stop'
$Exe = (Resolve-Path $Exe).Path
$RepoRoot = (Resolve-Path $RepoRoot).Path

$env:AERO_MODERN_MAX_VIS = '900'
Remove-Item Env:AERO_HARNESS_LOG -ErrorAction SilentlyContinue
Remove-Item Env:AERO_FRAME_LOG -ErrorAction SilentlyContinue

$tmpBase = Join-Path $env:TEMP ("aero_quiet_test_gfx_{0}" -f $PID)

function Invoke-Run {
    param([string]$ExtraEnv, [string]$Tag)
    $stderrPath = Join-Path $env:TEMP ("aero_quiet_test_stderr_{0}_{1}.txt" -f $PID, $Tag)
    $stdoutPath = Join-Path $env:TEMP ("aero_quiet_test_stdout_{0}_{1}.txt" -f $PID, $Tag)
    $envChild = "${tmpBase}_$Tag.json"
    '{}' | Set-Content -Path $envChild -Encoding utf8
    $ps = [System.Diagnostics.ProcessStartInfo]::new()
    $ps.FileName = $Exe
    $ps.WorkingDirectory = $RepoRoot
    $ps.UseShellExecute = $false
    $ps.RedirectStandardError = $true
    $ps.RedirectStandardOutput = $true
    $ps.EnvironmentVariables['AERO_GRAPHICS_CONFIG'] = $envChild
    $ps.EnvironmentVariables['AERO_MODERN_MAX_VIS'] = '900'
    foreach ($kv in $ExtraEnv.Split(';', [System.StringSplitOptions]::RemoveEmptyEntries)) {
        $name, $val = $kv.Split('=', 2)
        if ($val -eq $null) { $ps.EnvironmentVariables.Remove($name) }
        else                { $ps.EnvironmentVariables[$name] = $val }
    }
    $ps.EnvironmentVariables.Remove('AERO_HARNESS_LOG')
    $ps.EnvironmentVariables.Remove('AERO_FRAME_LOG')
    $p = [System.Diagnostics.Process]::Start($ps)
    $exitedCleanly = $p.WaitForExit(120000)
    if (-not $exitedCleanly) { $p.Kill(); $p.WaitForExit() }
    $log = ($p.StandardError.ReadToEnd()) -as [string]
    if ($log -eq $null) { $log = '' }
    $exitCode = $p.ExitCode
    $p.Dispose()
    Remove-Item $envChild -ErrorAction SilentlyContinue
    [pscustomobject]@{
        Log       = $log
        TimedOut  = -not $exitedCleanly
        ExitCode  = $exitCode
        StderrPath = $stderrPath
        StdoutPath = $stdoutPath
    }
}

$failures = 0

function Test-RunQuietness {
    param([string]$Label, [string]$Log, [string[]]$PathMarkers, [string[]]$GfxMarkerKinds)
    Write-Host "--- Leg: $Label ---"
    foreach ($marker in $PathMarkers) {
        if (-not $Log.Contains($marker)) {
            Write-Host "FAIL: $Label -- sanity marker missing: $marker (run never reached $Label path)"
            $script:failures++
        }
    }
    foreach ($kind in $GfxMarkerKinds) {
        $hits = @([regex]::Matches($Log, [regex]::Escape($kind) + ' send_dl count='))
        if ($hits.Count -gt 0) {
            Write-Host "FAIL: $Label -- $($hits.Count) '$kind send_dl count=' heartbeat line(s) in a default run (must require AERO_HARNESS_LOG=1)"
            $script:failures++
        }
    }
    $swaps = @([regex]::Matches($Log, '\[probe\] fb swap #(\d+)'))
    foreach ($m in $swaps) {
        if ([int]$m.Groups[1].Value -gt 8) {
            Write-Host "FAIL: $Label -- periodic fb-swap line in a default run: $($m.Value) (must require AERO_HARNESS_LOG=1)"
            $script:failures++
            break
        }
    }
}

$r1 = Invoke-Run -ExtraEnv '' -Tag 'rt64'
if ($r1.TimedOut) {
    Write-Host "FAIL: game did not exit within 120 s on RT64 leg (AERO_MODERN_MAX_VIS=900 should stop it)"
    $failures++
} else {
    Test-RunQuietness -Label 'rt64' -Log $r1.Log `
        -PathMarkers @('[rt64] RT64 renderer initialised', '[probe] FIRST VI retrace') `
        -GfxMarkerKinds @('[rt64]')
}

$r2 = Invoke-Run -ExtraEnv 'AERO_HEADLESS=1' -Tag 'swrender'
if ($r2.TimedOut) {
    Write-Host "FAIL: game did not exit within 120 s on swrender leg (AERO_MODERN_MAX_VIS=900 should stop it)"
    $failures++
} else {
    Test-RunQuietness -Label 'swrender' -Log $r2.Log `
        -PathMarkers @('[probe] FIRST VI retrace') `
        -GfxMarkerKinds @('[gfx]')
    if (-not $r2.Log.Contains('[gfx]')) {
        Write-Host "FAIL: swrender leg never exercised the gfx heartbeat path (run exited too early)"
        $failures++
    }
}

$pathsToRemove = @($tmpBase.json, $r1.StderrPath, $r1.StdoutPath, $r2.StderrPath, $r2.StdoutPath) | Where-Object { $_ -and (Test-Path $_ -ErrorAction SilentlyContinue) }
foreach ($p in $pathsToRemove) { Remove-Item $p -ErrorAction SilentlyContinue }

if ($failures -eq 0) {
    Write-Host "PASS: both render paths (RT64 default + headless swrender under AERO_HEADLESS=1) emitted no periodic hot-thread stderr lines"
    exit 0
}
exit 1
