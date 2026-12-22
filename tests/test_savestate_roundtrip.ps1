$ErrorActionPreference = "Stop"
$repo = Split-Path $PSScriptRoot -Parent
$exe  = Join-Path $repo "build\aerogauge_modern.exe"
$rom  = Join-Path $repo "AeroGauge (USA).z64"
if (-not (Test-Path $exe) -or (-not (Test-Path $rom))) {
    Write-Host "SKIP: needs build\aerogauge_modern.exe and the ROM"
    exit 77
}
$tmp   = [System.IO.Path]::GetTempPath()
$state = Join-Path $tmp "aero_test_savestate.astate"
$log1  = Join-Path $tmp "aero_test_savestate_save.log"
$log2  = Join-Path $tmp "aero_test_savestate_load.log"
Remove-Item $state -ErrorAction SilentlyContinue

$env:AERO_HEADLESS = "1"
$env:AERO_WARP = "1"
$env:AERO_STATE_SAVE = $state
$env:AERO_STATE_SAVE_DELAY = "120"
$env:AERO_MODERN_MAX_VIS = "3500"
$p = Start-Process -FilePath $exe -WorkingDirectory $repo -RedirectStandardError $log1 -PassThru -WindowStyle Hidden -Wait
Remove-Item Env:AERO_STATE_SAVE, Env:AERO_STATE_SAVE_DELAY -ErrorAction SilentlyContinue
if ($p.ExitCode -ne 0) {
    Write-Host "FAIL: capture run exit code $($p.ExitCode); log: $log1"
    exit 1
}
if (-not (Select-String -Path $log1 -Pattern "\[savestate\] saved" -Quiet)) {
    Write-Host "FAIL: capture run never saved a snapshot; log: $log1"
    exit 1
}

$env:AERO_STATE_LOAD = $state
$env:AERO_STATE_LOAD_SCENE = "5"
$env:AERO_STATE_LOAD_DELAY = "60"
$env:AERO_MODERN_MAX_VIS = "4500"
$p = Start-Process -FilePath $exe -WorkingDirectory $repo -RedirectStandardError $log2 -PassThru -WindowStyle Hidden -Wait
Remove-Item Env:AERO_HEADLESS, Env:AERO_WARP, Env:AERO_MODERN_MAX_VIS, `
            Env:AERO_STATE_LOAD, Env:AERO_STATE_LOAD_SCENE, Env:AERO_STATE_LOAD_DELAY -ErrorAction SilentlyContinue
if ($p.ExitCode -ne 0) {
    Write-Host "FAIL: restore run exit code $($p.ExitCode); log: $log2"
    exit 1
}
if (-not (Select-String -Path $log2 -Pattern "\[savestate\] loaded" -Quiet)) {
    Write-Host "FAIL: restore run never loaded the snapshot; log: $log2"
    exit 1
}
$lastLine = (Select-String -Path $log2 -Pattern "\[state\] vi=" | Select-Object -Last 1).Line
if ($lastLine -notmatch "scene=5 .*phase=3") {
    Write-Host "FAIL: post-restore world left the race (last transition: $lastLine); log: $log2"
    exit 1
}
Write-Host "PASS: settled race snapshot restored over a warped race and kept racing"
exit 0
