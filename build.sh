#!/usr/bin/env bash

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

CLEAN=0
for arg in "$@"; do
    case "$arg" in
        --clean) CLEAN=1 ;;
        -h|--help)
            sed -n '2,30p' "$0"; exit 0 ;;
        *) echo "Unknown arg: $arg (try --help)" >&2; exit 1 ;;
    esac
done

log()  { printf '\033[1;36m%s\033[0m\n' "$*"; }
warn() { printf '\033[1;33mWARN\033[0m %s\n' "$*" >&2; }
die()  { printf '\033[1;31mERR\033[0m  %s\n' "$*" >&2; exit 1; }

log "[repo] $(pwd)"

for tool in cmake gcc g++ ninja git; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        die "missing tool: $tool. Install with:
  Debian/Ubuntu:
  sudo apt-get install -y --no-install-recommends \\
    build-essential cmake ninja-build python3 pkg-config \\
    libsdl2-dev libvulkan-dev libfreetype-dev \\
    libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev \\
    libdbus-1-dev
  Fedora:
  sudo dnf install -y \\
    gcc gcc-c++ cmake ninja-build python3 pkgconf-pkg-config \\
    SDL2-devel vulkan-loader-devel vulkan-headers freetype-devel \\
    libX11-devel libXrandr-devel libXinerama-devel libXcursor-devel libXi-devel \\
    dbus-devel"
    fi
done

NPROC="$(nproc)"
log "[tools] cmake=$(command -v cmake)  gcc=$(command -v gcc)  g++=$(command -v g++)  ninja=$(command -v ninja)  nproc=$NPROC"

PYTHON3_EXECUTABLE="${Python3_EXECUTABLE:-}"
if [[ -z "$PYTHON3_EXECUTABLE" ]]; then
    for candidate in python3 python py; do
        if command -v "$candidate" >/dev/null 2>&1 && "$candidate" -c 'import sys' >/dev/null 2>&1; then
            PYTHON3_EXECUTABLE="$(command -v "$candidate")"
            break
        fi
    done
fi
[[ -n "$PYTHON3_EXECUTABLE" ]] || die "missing Python 3 interpreter. Install python3 or set Python3_EXECUTABLE."
log "[tools] python=$PYTHON3_EXECUTABLE"

ROM="${ROM_FILENAME:-AeroGauge (USA).z64}"
if [ ! -f "$ROM" ]; then
    die "missing ROM: $ROM
Place your legally-dumped USA ROM at the repo root and re-run."
fi

log ""
log "[1/5] Initialising submodules..."
git submodule update --init --recursive

log "[2/5] Applying dependency patches..."
"$PYTHON3_EXECUTABLE" -B scripts/dependency_patches.py --platform linux

if [ "$CLEAN" -eq 1 ] && [ -d build ]; then
    log ""
    log "[clean] Removing build/..."
    rm -rf build
fi

log ""
log "[3/5] Configuring CMake (first pass)..."
mkdir -p build
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ \
    "-DPython3_EXECUTABLE=$PYTHON3_EXECUTABLE"

log "[4/5] Building N64RecompCLI + RSPRecomp..."
cmake --build build --target N64RecompCLI RSPRecomp -j"$NPROC"

log "[4/5] Regenerating RecompiledFuncs/ and src/aspMain.cpp..."
N64RECOMP=build/lib/N64ModernRuntime/librecomp/N64Recomp/N64Recomp
RSPRECOMP=build/lib/N64ModernRuntime/librecomp/N64Recomp/RSPRecomp
[ -x "$N64RECOMP" ] || die "missing tool: $N64RECOMP"
[ -x "$RSPRECOMP" ] || die "missing tool: $RSPRECOMP"
rm -f RecompiledFuncs/funcs_*.c
"$N64RECOMP" aerogauge.us.toml
"$PYTHON3_EXECUTABLE" -B scripts/recompile_japan.py "$N64RECOMP"
if [[ -f aspMain.us.toml ]]; then
    "$RSPRECOMP" aspMain.us.toml
else
    log "  (aspMain.us.toml not present yet - skipping RSPRecomp; audio ucode TBD)"
fi

log "[4/5] Configuring CMake (second pass — wires in generated sources)..."
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ \
    "-DPython3_EXECUTABLE=$PYTHON3_EXECUTABLE"

log ""
log "[5/5] Building aerogauge_modern..."
cmake --build build --target aerogauge_modern -j"$NPROC"

EXE=build/aerogauge_modern
if [ -x "$EXE" ]; then
    log ""
    log "[done] $EXE  ($(stat -c '%y' "$EXE" 2>/dev/null || stat -f '%Sm' "$EXE"))"
    log "Run from repo root:  ./build/aerogauge_modern"
else
    warn "aerogauge_modern not found at expected path: $EXE"
fi
