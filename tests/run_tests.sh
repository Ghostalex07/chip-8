#!/usr/bin/env bash
# Headless verification of the CHIP-8 core against the Timendus
# chip-8-test-suite (https://github.com/Timendus/chip8-test-suite) plus the
# bundled tests (error handling, SCHIP extensions, save states/rewind and
# the catch game).
#
# The suite's ROMs are GPL and are not bundled in this repository. Either
# point SUITE_BIN at the suite's bin/ directory or copy the .ch8 files
# into tests/roms/:
#
#   git clone --branch v4.3 https://github.com/Timendus/chip8-test-suite
#   SUITE_BIN=chip8-test-suite/bin tests/run_tests.sh
#
# Without the suite the bundled tests still run and the suite checks are
# reported as SKIP (exit status 0). Set REQUIRE_SUITE=1 to make a missing
# suite a failure (used by CI's full job).
set -u
cd "$(dirname "$0")/.."

ROM_DIR="${SUITE_BIN:-tests/roms}"
CC="${CC:-gcc}"
CFLAGS="${CFLAGS:--std=c99 -Wall -Wextra -pedantic -O2} -Isrc"
BUILD=tests/.build
SUITE_ROMS="1-chip8-logo.ch8 2-ibm-logo.ch8 3-corax+.ch8 4-flags.ch8 5-quirks.ch8 6-keypad.ch8 7-beep.ch8 8-scrolling.ch8"

failures=0
pass() { printf 'PASS  %s\n' "$1"; }
fail() { printf 'FAIL  %s\n' "$1"; failures=$((failures + 1)); }
skip() { printf 'SKIP  %s\n' "$1"; }

have_suite=1
for rom in $SUITE_ROMS; do
    if [ ! -f "$ROM_DIR/$rom" ]; then
        have_suite=0
    fi
done
if [ "$have_suite" -eq 0 ]; then
    echo "Suite ROMs not found in '$ROM_DIR' (GPL, not bundled)."
    echo "Get v4.3 from https://github.com/Timendus/chip8-test-suite and set"
    echo "SUITE_BIN or copy its bin/*.ch8 into tests/roms/."
fi

mkdir -p "$BUILD"

echo "== build harnesses =="
$CC $CFLAGS -o "$BUILD/dump" tests/dump.c src/chip8.c || exit 1
$CC $CFLAGS -o "$BUILD/fx0a" tests/test_fx0a.c src/chip8.c || exit 1
$CC $CFLAGS -o "$BUILD/errors" tests/test_errors.c src/chip8.c || exit 1
$CC $CFLAGS -o "$BUILD/catch" tests/test_catch.c src/chip8.c || exit 1
$CC $CFLAGS -o "$BUILD/extensions" tests/test_extensions.c src/chip8.c || exit 1
$CC $CFLAGS -o "$BUILD/xochip" tests/test_xochip.c src/chip8.c || exit 1
$CC $CFLAGS -o "$BUILD/disasm" tests/test_disasm.c src/chip8.c src/disasm.c || exit 1
$CC $CFLAGS -o "$BUILD/state" tests/test_state.c src/chip8.c src/state.c \
    src/rewind.c || exit 1
$CC $CFLAGS $(sdl2-config --cflags) -o "$BUILD/input" tests/test_input.c \
    src/input.c src/chip8.c $(sdl2-config --libs) || exit 1
$CC $CFLAGS -o "$BUILD/config" tests/test_config.c src/config.c || exit 1
$CC $CFLAGS -o "$BUILD/replay" tests/test_replay.c src/chip8.c src/replay.c \
    || exit 1
$CC $CFLAGS -o "$BUILD/gif" tests/test_gif.c src/chip8.c src/gif.c || exit 1
$CC $CFLAGS -o "$BUILD/fuzz" tests/test_fuzz.c src/chip8.c || exit 1

# The bundled game is assembled from source on every run: games/catch.asm
# is the source of truth, games/catch.ch8 the build product.
python3 games/assemble.py || exit 1

# run <rom> <cycles> <fb> [poke] [keys] [schip] -> 0 when stderr stays empty
run() {
    local rom="$1" cycles="$2" fb="$3" poke="${4:-0}" keys="${5:-0}" schip="${6:-0}"
    "$BUILD/dump" "$ROM_DIR/$rom" "$cycles" "$fb" "$poke" "$keys" "$schip" \
        2>"$BUILD/stderr.txt" >/dev/null
    if [ -s "$BUILD/stderr.txt" ]; then
        echo "  stderr:"
        sort -u "$BUILD/stderr.txt" | head -5 | sed 's/^/    /'
        return 1
    fi
    return 0
}

echo "== bundled tests =="

# AGENTS.md error-handling conventions: stderr in English, the bad
# instruction is skipped (never abort), 12-bit PC wrap, message
# deduplication and ROM-load failures. Needs no suite ROMs.
if "$BUILD/errors" >"$BUILD/errors.log"; then
    pass "error-handling"
else
    sed 's/^/  /' "$BUILD/errors.log"
    fail "error-handling"
fi

# CHIP-48/SUPER-CHIP extensions: mode switching, 2x2 lores drawing, hires
# DXY0, scrolling, fonts, RPL flags, exit and the SCHIP quirk profile.
if "$BUILD/extensions" >"$BUILD/extensions.log"; then
    pass "schip-extensions"
else
    sed 's/^/  /' "$BUILD/extensions.log"
    fail "schip-extensions"
fi

# XO-CHIP extensions: 16-bit I/PC, 64 KB data, ranged copy, two planes,
# long addresses with double-wide skips, scroll-up and pattern audio.
if "$BUILD/xochip" >"$BUILD/xochip.log"; then
    pass "xochip-extensions"
else
    sed 's/^/  /' "$BUILD/xochip.log"
    fail "xochip-extensions"
fi

# Disassembler: every opcode family and the XO double-wide instruction.
if "$BUILD/disasm" >"$BUILD/disasm.log"; then
    pass "disassembler"
else
    sed 's/^/  /' "$BUILD/disasm.log"
    fail "disassembler"
fi

# Save states: field-exact roundtrip and rejection of corrupt files.
# Rewind: ring-buffer ordering, capacity and clear.
if "$BUILD/state" >"$BUILD/state.log" 2>"$BUILD/state.err"; then
    pass "save-states-rewind"
else
    sed 's/^/  /' "$BUILD/state.log"
    sed 's/^/  /' "$BUILD/state.err"
    fail "save-states-rewind"
fi

# The bundled game (games/catch.ch8) played headless: catching scores,
# missing does not, the paddle reaches its edges, the score is drawn.
if "$BUILD/catch" >"$BUILD/catch.log" 2>"$BUILD/catch.err" &&
   [ ! -s "$BUILD/catch.err" ]; then
    pass "catch-game"
else
    sed 's/^/  /' "$BUILD/catch.log"
    sed 's/^/  /' "$BUILD/catch.err"
    fail "catch-game"
fi

# Keyboard shortcuts and gamepad-less input initialization.
if "$BUILD/input" >"$BUILD/input.log" 2>"$BUILD/input.err"; then
    pass "input-shortcuts"
else
    sed 's/^/  /' "$BUILD/input.log"
    sed 's/^/  /' "$BUILD/input.err"
    fail "input-shortcuts"
fi

# Configuration file parsing (all keys, invalid values, missing files).
if "$BUILD/config" >"$BUILD/config.log" 2>"$BUILD/config.err"; then
    pass "config-file"
else
    sed 's/^/  /' "$BUILD/config.log"
    sed 's/^/  /' "$BUILD/config.err"
    fail "config-file"
fi

# Deterministic input replays: header/frames roundtrip, corruption
# rejection, ROM fingerprinting and bit-exact playback.
if "$BUILD/replay" >"$BUILD/replay.log" 2>"$BUILD/replay.err"; then
    pass "replay-recording"
else
    sed 's/^/  /' "$BUILD/replay.log"
    sed 's/^/  /' "$BUILD/replay.err"
    fail "replay-recording"
fi

# Animated GIF: header/trailer plus 3 image frames, validated structurally.
if "$BUILD/gif" >"$BUILD/gif.log" 2>"$BUILD/gif.err" &&
   python3 tests/check_gif.py "$BUILD/gif_test.gif" 3; then
    pass "gif-recording"
else
    sed 's/^/  /' "$BUILD/gif.log"
    sed 's/^/  /' "$BUILD/gif.err"
    fail "gif-recording"
fi

# Deterministic opcode fuzzing: stack/PC/screen invariants under random code.
if "$BUILD/fuzz" >"$BUILD/fuzz.log" 2>"$BUILD/fuzz.err"; then
    pass "opcode-fuzzing"
else
    sed 's/^/  /' "$BUILD/fuzz.log"
    sed 's/^/  /' "$BUILD/fuzz.err"
    fail "opcode-fuzzing"
fi

# WAV capture through the real SDL binary (dummy audio device is fine: the
# header must always be valid and the data chunk consistent).
if SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
       ./chip8 games/catch.ch8 --frames 20 --rewind 0 \
       --record-audio "$BUILD/audio.wav" >"$BUILD/wav.log" 2>"$BUILD/wav.err" &&
   python3 tests/check_wav.py "$BUILD/audio.wav" >>"$BUILD/wav.log" 2>&1; then
    pass "wav-recording"
else
    sed 's/^/  /' "$BUILD/wav.log"
    sed 's/^/  /' "$BUILD/wav.err"
    fail "wav-recording"
fi

echo "== chip-8-test-suite =="
if [ "$have_suite" -eq 0 ]; then
    skip "suite tests (set SUITE_BIN or tests/roms/)"
else

if run 1-chip8-logo.ch8 3000 "$BUILD/fb_logo.bin"; then pass "1-chip8-logo"; else fail "1-chip8-logo"; fi
if run 2-ibm-logo.ch8 3000 "$BUILD/fb_ibm.bin"; then pass "2-ibm-logo"; else fail "2-ibm-logo"; fi

if run "3-corax+.ch8" 6000 "$BUILD/fb_corax.bin"; then
    if python3 tests/check_corax.py "$BUILD/fb_corax.bin"; then pass "3-corax+"; else fail "3-corax+"; fi
else
    fail "3-corax+ (stderr)"
fi

if run 4-flags.ch8 10000 "$BUILD/fb_flags.bin"; then
    if python3 tests/check_flags.py "$BUILD/fb_flags.bin"; then pass "4-flags"; else fail "4-flags"; fi
else
    fail "4-flags (stderr)"
fi

# poke 0x1FF=1: the menu auto-selects the CHIP-8 platform
if run 5-quirks.ch8 60000 "$BUILD/fb_quirks.bin" 1; then
    if python3 tests/check_quirks.py "$BUILD/fb_quirks.bin"; then pass "5-quirks"; else fail "5-quirks"; fi
else
    fail "5-quirks (stderr)"
fi

# EX9E/EXA1: four runs (opcode x keys held) compared pairwise
kp_ok=1
run 6-keypad.ch8 60000 "$BUILD/k_e1.bin" 1 0    || kp_ok=0
run 6-keypad.ch8 60000 "$BUILD/k_e2.bin" 1 ffff || kp_ok=0
run 6-keypad.ch8 60000 "$BUILD/k_u1.bin" 2 0    || kp_ok=0
run 6-keypad.ch8 60000 "$BUILD/k_u2.bin" 2 ffff || kp_ok=0
if [ "$kp_ok" -eq 1 ] &&
   python3 tests/check_keypad.py EX9E "$BUILD/k_e1.bin" "$BUILD/k_e2.bin" \
       "$BUILD/k_u1.bin" "$BUILD/k_u2.bin"; then
    pass "6-keypad EX9E/EXA1"
else
    fail "6-keypad EX9E/EXA1"
fi

# FX0A: press-and-release driver with its own timing checks
if "$BUILD/fx0a" "$ROM_DIR/6-keypad.ch8" 30000 "$BUILD/k_fx0a.bin" \
        >"$BUILD/fx0a.log" 2>"$BUILD/fx0a.err" &&
   [ ! -s "$BUILD/fx0a.err" ] &&
   python3 tests/check_keypad.py FX0A "$BUILD/k_fx0a.bin"; then
    pass "6-keypad FX0A"
else
    sed 's/^/  /' "$BUILD/fx0a.log" | tail -4
    fail "6-keypad FX0A"
fi

# 7-beep: the sound icon must be on early and off later
if run 7-beep.ch8 50 "$BUILD/beep_on.bin" &&
   run 7-beep.ch8 150 "$BUILD/beep_off.bin"; then
    if python3 tests/check_beep.py "$BUILD/beep_on.bin" "$BUILD/beep_off.bin"; then
        pass "7-beep"
    else
        fail "7-beep"
    fi
else
    fail "7-beep (stderr)"
fi

# 8-scrolling: with --schip and the modern lores platform selected, the ROM
# must run without hitting an unknown opcode. The exact scroll distances are
# covered by tests/test_extensions.c.
if run 8-scrolling.ch8 60000 "$BUILD/fb_scroll.bin" 1 "" 1; then
    pass "8-scrolling (schip)"
else
    fail "8-scrolling (schip)"
fi

fi # have_suite

echo "== result =="
if [ "$failures" -ne 0 ]; then
    echo "$failures test(s) failed"
    exit 1
fi
if [ "$have_suite" -eq 0 ] && [ "${REQUIRE_SUITE:-0}" = "1" ]; then
    echo "REQUIRE_SUITE=1 but the suite ROMs were not found in '$ROM_DIR'" >&2
    exit 2
fi
echo "all tests passed"
