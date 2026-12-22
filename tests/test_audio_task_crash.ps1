$ErrorActionPreference = "Stop"
$repo = Split-Path $PSScriptRoot -Parent
$exe  = Join-Path $repo "build\aerogauge_modern.exe"
$rom  = Join-Path $repo "AeroGauge (USA).z64"
if (-not (Test-Path $exe) -or (-not (Test-Path $rom))) {
    Write-Host "SKIP: needs build\aerogauge_modern.exe and the ROM"
    exit 77
}
$log = Join-Path ([System.IO.Path]::GetTempPath()) "aero_test_audio_task_crash.log"
$env:AERO_WARP = "1"
$env:AERO_MODERN_MAX_VIS = "3600"
$env:AERO_HEADLESS = "1"
$p = Start-Process -FilePath $exe -WorkingDirectory $repo -RedirectStandardError $log -PassThru -WindowStyle Hidden -Wait
$txt = Get-Content $log -Raw
Remove-Item Env:AERO_WARP, Env:AERO_MODERN_MAX_VIS, Env:AERO_HEADLESS -ErrorAction SilentlyContinue
if ($p.ExitCode -ne 0) {
    Write-Host "FAIL: exit code $($p.ExitCode); log: $log"
    exit 1
}
if ($txt.Contains("Unhandled jump target") -or $txt.Contains("exited unexpectedly")) {
    Write-Host "FAIL: RSP microcode crash signature in stderr; log: $log"
    exit 1
}
if (-not $txt.Contains("first NON-SILENT buffer")) {
    Write-Host "FAIL: audio pipeline produced no PCM (crash fix must not silence audio); log: $log"
    exit 1
}
Write-Host "PASS: 3600-VI headless race, audio live, no RSP crash"
exit 0
