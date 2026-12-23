[CmdletBinding()]
param(
    [switch]$Clean,
    [string]$RomPath = 'AeroGauge (USA).z64'
)

$ErrorActionPreference = 'Continue'

$ScriptDir = [System.IO.Path]::GetFullPath((Split-Path -Parent $MyInvocation.MyCommand.Path))
Push-Location $ScriptDir
try {
    $RepoRoot = $ScriptDir
    Set-Location $RepoRoot
    Write-Host "[repo] $RepoRoot" -ForegroundColor DarkGray

    $PythonScripts = $env:AERO_PYTHON_SCRIPTS
    if (-not $PythonScripts -and $env:LOCALAPPDATA) {
        $pyRoot = Join-Path $env:LOCALAPPDATA 'Programs\Python'
        if (Test-Path $pyRoot) {
            $candidate = Get-ChildItem -Path $pyRoot -Directory -Filter 'Python*' -ErrorAction SilentlyContinue |
                Sort-Object Name -Descending |
                ForEach-Object { Join-Path $_.FullName 'Scripts' } |
                Where-Object { Test-Path (Join-Path $_ 'cmake.exe') } |
                Select-Object -First 1
            if ($candidate) { $PythonScripts = $candidate }
        }
    }
    $MinGW         = 'C:\ProgramData\mingw64\mingw64\bin'
    $NewPrefix     = @($PythonScripts, $MinGW) | Where-Object { $_ -and (Test-Path $_) }
    if ($NewPrefix.Count -gt 0) {
        $env:PATH = ($NewPrefix -join ';') + ';' + $env:PATH
        Write-Host ("[path] + {0}" -f ($NewPrefix -join '; ')) -ForegroundColor DarkGray
    }

    $cmake = (Get-Command cmake.exe -ErrorAction SilentlyContinue).Source
    $gcc   = (Get-Command gcc.exe   -ErrorAction SilentlyContinue).Source
    $gxx   = (Get-Command g++.exe   -ErrorAction SilentlyContinue).Source
    $ninja = (Get-Command ninja.exe -ErrorAction SilentlyContinue).Source
    if (-not $cmake) { throw 'cmake.exe not on PATH. Set $env:AERO_PYTHON_SCRIPTS to Python''s Scripts dir, add it to PATH manually, or install CMake.' }
    if (-not $gcc)   { throw 'gcc.exe not on PATH. Add MinGW to $env:PATH (see comment in script).' }
    if (-not $gxx)   { throw 'g++.exe not on PATH. Add MinGW to $env:PATH.' }
    if (-not $ninja) { throw 'ninja not on PATH. Install it (pip install ninja) and put on PATH.' }
    $python = $null
    $pyLauncher = (Get-Command py.exe -ErrorAction SilentlyContinue).Source
    if ($pyLauncher) {
        $resolved = (& $pyLauncher -3 -c 'import sys; print(sys.executable)' 2>$null | Select-Object -Last 1)
        if ($LASTEXITCODE -eq 0 -and $resolved) { $python = $resolved.Trim() }
    }
    if (-not $python) {
        foreach ($candidate in (Get-Command python.exe -All -ErrorAction SilentlyContinue)) {
            & $candidate.Source -c 'import sys' >$null 2>&1
            if ($LASTEXITCODE -eq 0) { $python = $candidate.Source; break }
        }
    }
    if (-not $python) { throw 'Python 3 interpreter not found. Install Python 3 or set it on PATH.' }
    Write-Host "[tools] cmake=$cmake" -ForegroundColor DarkGray
    Write-Host "[tools] gcc=$gcc"     -ForegroundColor DarkGray
    Write-Host "[tools] g++=$gxx"     -ForegroundColor DarkGray
    Write-Host "[tools] ninja=$ninja" -ForegroundColor DarkGray
    Write-Host "[tools] python=$python" -ForegroundColor DarkGray

    $cmakeVersion = (& $cmake --version | Select-Object -First 1) -replace 'cmake version ', ''
    if ($cmakeVersion -like '3.25*') {
        Write-Warning "cmake $cmakeVersion looks like MSYS2's buggy 3.25.1; move $PythonScripts ahead of MSYS2 on PATH."
    }

    if (-not (Test-Path $RomPath)) {
        throw "Missing ROM: $RomPath. Place your legally-dumped USA ROM at the repo root (or pass -RomPath)."
    }

    git config --global core.longpaths true | Out-Null
    git config --global core.autocrlf false | Out-Null
    Write-Host "`n[1/5] Initialising submodules..." -ForegroundColor Cyan
    git submodule update --init --recursive | Out-Null
    if ($LASTEXITCODE -ne 0) { throw 'submodule update failed.' }

    Write-Host "[2/5] Applying dependency patches..." -ForegroundColor Cyan
    & $python -B scripts/dependency_patches.py --platform windows
    if ($LASTEXITCODE -ne 0) { throw 'Dependency patch setup failed; local edits were preserved.' }

    if ($Clean -and (Test-Path build)) {
        Write-Host "`n[clean] Removing build/..." -ForegroundColor Yellow
        Remove-Item -Recurse -Force build
    }

    Write-Host "`n[3/5] Configuring CMake (first pass)..." -ForegroundColor Cyan
    if (-not (Test-Path build)) { New-Item -ItemType Directory build | Out-Null }
    $cmakeConfigureArgs = @(
        '-S', '.', '-B', 'build', '-G', 'Ninja',
        '-DCMAKE_BUILD_TYPE=Release',
        '-DCMAKE_C_COMPILER=gcc.exe',
        '-DCMAKE_CXX_COMPILER=g++.exe',
        "-DPython3_EXECUTABLE=$python"
    )
    & $cmake @cmakeConfigureArgs
    if ($LASTEXITCODE -ne 0) { throw 'cmake configure failed.' }

    Write-Host "[4/5] Building N64RecompCLI + RSPRecomp..." -ForegroundColor Cyan
    & $cmake --build build --target N64RecompCLI RSPRecomp -j
    if ($LASTEXITCODE -ne 0) { throw 'recompiler tool build failed.' }

    Write-Host "[4/5] Regenerating RecompiledFuncs/..." -ForegroundColor Cyan
    $n64recomp = (Resolve-Path 'build/lib/N64ModernRuntime/librecomp/N64Recomp/N64Recomp.exe').Path
    if (-not (Test-Path $n64recomp)) { throw "missing tool: $n64recomp" }
    Remove-Item RecompiledFuncs/funcs_*.c -ErrorAction SilentlyContinue
    & $n64recomp aerogauge.us.toml
    if ($LASTEXITCODE -ne 0) { throw 'N64Recomp failed.' }
    & $python -B scripts/recompile_japan.py $n64recomp
    if ($LASTEXITCODE -ne 0) { throw 'Japanese N64Recomp failed.' }
    if (Test-Path 'aspMain.us.toml') {
        $rsprecomp = (Resolve-Path 'build/lib/N64ModernRuntime/librecomp/N64Recomp/RSPRecomp.exe').Path
        & $rsprecomp aspMain.us.toml
        if ($LASTEXITCODE -ne 0) { throw 'RSPRecomp failed.' }
    } else {
        Write-Host "  (aspMain.us.toml not present yet - skipping RSPRecomp; audio ucode TBD)" -ForegroundColor DarkGray
    }

    Write-Host "[4/5] Configuring CMake (second pass - wires in generated sources)..." -ForegroundColor Cyan
    & $cmake @cmakeConfigureArgs
    if ($LASTEXITCODE -ne 0) { throw 'cmake second configure failed.' }

    Write-Host "`n[5/5] Building aerogauge_modern..." -ForegroundColor Cyan
    & $cmake --build build --target aerogauge_modern -j
    if ($LASTEXITCODE -ne 0) { throw 'aerogauge_modern build failed.' }

    $exe = Join-Path $RepoRoot 'build\aerogauge_modern.exe'
    if (Test-Path $exe) {
        $stamp = (Get-Item $exe).LastWriteTime
        Write-Host "`n[done] $exe  ($stamp)" -ForegroundColor Green
        Write-Host "Run from repo root:  .\build\aerogauge_modern.exe" -ForegroundColor Green
    } else {
        Write-Warning "aerogauge_modern.exe not found at expected path."
    }
}
finally {
    Pop-Location
}
