#!/usr/bin/env bash
# miyoo/tools/smoke_arm.sh <build tree> [exit interrupt]: the ARM build under qemu-arm, from boot into a race, once per way
# of drawing. Every run must print the same hashes of N64 memory and of the picture (AERO_STATEHASH). The 32-bit PC build
# has no NEON and no second core, so it shows whether the fast rows draw what the plain C does.
# Needs qemu-arm, two cores and the tree's build/miyoo and build/hh-pc. JOBS=<n>: runs at a time (each uses two cores).
set -euo pipefail
TREE=$(cd "${1:?build tree}" && pwd)
EXIT_AT=${2:-2600}
ARM="$TREE/build/miyoo/aerogauge"; PC="$TREE/build/hh-pc/aerogauge"
SYSROOT="${MIYOO_TOOLCHAIN:-/opt/miyoomini-toolchain}/usr/arm-linux-gnueabihf/sysroot"
JOBS=${JOBS:-$(( ($(nproc) + 1) / 2 ))}
# START, then A through the menus into a race
KEYS=560:s,570:
for ((vi = 700; vi < EXIT_AT; vi += 130)); do KEYS+=",$vi:a,$((vi + 10)):"; done
OUT=${SMOKE_OUT:-$(mktemp -d)}
[ -n "${SMOKE_OUT:-}" ] || trap 'rm -rf "$OUT"' EXIT

run() { # <name> <program...> -- <NAME=value...>
    local name=$1 d="$OUT/$1" cmd=() pace=(AERO_NOPACE=1); shift
    [ "$name" != paced ] || pace=()
    while [ "$1" != -- ]; do cmd+=("$1"); shift; done; shift
    mkdir -p "$d/data" "$d/save"
    (cd "$d" && env SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy AERO_ROM="$TREE/rom.z64" AERO_DATA="$d/data" \
        AERO_SAVE_DIR="$d/save" "${pace[@]}" AERO_EXIT_AT="$EXIT_AT" AERO_PADSCRIPT="$KEYS" AERO_STATEHASH=20 "$@" \
        timeout "${LIMIT:-600}" "${cmd[@]}" > "$d/out" 2>&1) || echo "exit status $?" > "$d/failed"
    cat "$d/out" "$d/data/console.log" "$d/aero_save/console.log" 2>/dev/null > "$d/log" || true # (not every build writes every one)
    grep '^STATE' "$d/log" | sort -u | sort -s -k3,3n > "$d/state" || true # (the logs overlap: the same line twice)
}
start() { while [ "$(jobs -rp | wc -l)" -ge "$JOBS" ]; do wait -n || true; done; run "$@" & }

PLAIN=()
for row in QUADSPAN QROW QROW8 ROW2D ROWE ROWQ ROWZ ROWFAST ROWNP2 WHITESPAN CMBNOZ BLENDBIL 2DBILNEON; do PLAIN+=("AERO_$row=0"); done
Q=(qemu-arm -L "$SYSROOT" "$ARM")
start default "${Q[@]}" --
start one-thread "${Q[@]}" -- AERO_THREADS=1
start plain-rows "${Q[@]}" -- "${PLAIN[@]}"
start pc "$PC" --
wait

bad=0
fail() { echo "FAIL: $*"; bad=1; }
want=$((EXIT_AT / 80)) # a sample every 20 frames: about one in 40 interrupts, fewer while the game loads
for d in "$OUT"/*/; do
    n=$(basename "$d"); s=$(wc -l < "$d/state")
    [ ! -e "$d/failed" ] || { fail "$n: $(cat "$d/failed")"; tail -n 15 "$d/log"; }
    [ "$s" -ge "$want" ] || fail "$n: $s samples, expected at least $want"
    p=$(awk '{print $NF}' "$d/state" | sort -u | wc -l)
    [ "$p" -ge 10 ] || fail "$n: only $p different pictures"
    twice=$(awk '{print $3}' "$d/state" | uniq -d | head -n 3 | tr '\n' ' ')
    [ -z "$twice" ] || fail "$n: frames with two different hashes: $twice"
    cmp -s "$OUT/one-thread/state" "$d/state" || { fail "$n differs from one-thread"; diff "$OUT/one-thread/state" "$d/state" | head -n 6 || true; }
    echo "  $n: $s samples, $p different pictures"
done
# The same game at its own speed on a simulated panel of the handheld's 59.77 Hz: do the pictures get a refresh to wait for?
# (how many is this machine's speed as much as the build's, so only none at all fails)
run paced "${Q[@]}" -- AERO_SIMPANEL=59.77
[ ! -e "$OUT/paced/failed" ] || { fail "paced: $(cat "$OUT/paced/failed")"; tail -n 15 "$OUT/paced/log"; }
grep -E 'panel: |PERF |SHOWN ' "$OUT/paced/log" | awk '!seen[$0]++' | cut -c1-240 | sed 's/^/  paced: /' || true
grep -qE 'paced [1-9][0-9]*,' "$OUT/paced/log" || fail "paced: no picture waited for its refresh"
grep -q 'worker: on' "$OUT/default/log" || fail "the second core did not start"
[ "$bad" = 0 ] && echo "smoke_arm: every run agrees"
exit "$bad"
