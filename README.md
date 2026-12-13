# CHIP-8 Emulator

[![CI](https://github.com/Ghostalex07/chip-8/actions/workflows/ci.yml/badge.svg)](https://github.com/Ghostalex07/chip-8/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

A CHIP-8 emulator written in C99 with SDL2. A learning project: the
machine logic lives in `src/chip8.c` and does not depend on SDL, so the
core can be tested headless.

![CHIP-8 splash screen](docs/screenshot-logo.png)

## Features

- Full CHIP-8 instruction set (34 opcodes), built warning-free with
  `-std=c99 -Wall -Wextra -pedantic`
- The five original COSMAC VIP quirks, switchable at runtime
- Optional CHIP-48 / SUPER-CHIP extensions (`--schip`): 128×64 hires
  mode, 16×16 sprites, scrolling, big font, HP48 flags and `00FD` exit
- Optional XO-CHIP extensions (`--xo`): two colour planes, 64 KB of data
  memory, 16-bit `I`/`PC`, scroll-up and pattern audio
- 440 Hz square-wave audio (or XO-CHIP pattern playback) while a ROM's
  sound timer runs
- Hex keypad mapped positionally over a QWERTY keyboard
- Fullscreen, pause and mute controls; resizable window with integer
  scaling
- Quality of life: `F4` reset, `Tab` fast-forward, `N` frame step (while
  paused), `F12` screenshots, `-`/`=` volume, four colour palettes (`F3`),
  `F2` CRT overlay and an optional FPS counter
- Persistent user configuration (`~/.config/chip8/config`), including
  per-key remapping of the hex keypad
- Audio capture to WAV (`--record-audio`)
- Deterministic input replays: record with `--record` and play back with
  `--replay`, bit for bit
- Developer tooling: instruction disassembler, `--trace` execution log and
  a headless `--bench` cycle benchmark
- Headless terminal debugger (`--debug`) with breakpoints, stepping and
  register/memory dumps; animated GIF capture (`--record-gif`)
- Game controller support (d-pad or left stick, face buttons and Start)
- Save states (`F5`/`F9`), nine numbered slots and up to 60 seconds of
  rewind history (hold `Backspace`)
- Headless test harness that verifies the core against the
  [Timendus chip-8-test-suite](https://github.com/Timendus/chip8-test-suite)
- An original bundled mini-game, `games/catch.ch8`, assembled from
  `games/catch.asm` and covered by the test harness

![The test suite passing](docs/screenshot-tests.png)
![Space Invaders running](docs/screenshot-game.png)

## Requirements

- gcc (with C99 support)
- make
- SDL2 (`sudo apt install libsdl2-dev` on Ubuntu/Debian)

## Build

```sh
make
```

To clean objects and the binary:

```sh
make clean
```

## Run

```sh
./chip8 <rom_path> [options]
```

| Option        | Description                                               | Default |
|---------------|-----------------------------------------------------------|---------|
| `--cycles N`  | Instructions executed per frame (N × 60 = CPU Hz)         | 10 (~600 Hz) |
| `--scale N`   | Window pixels per lores CHIP-8 pixel (minimum 2)          | 10 (640×320 window) |
| `--schip`     | Enable the CHIP-48 / SUPER-CHIP extensions                | off |
| `--xo`        | Enable XO-CHIP (implies `--schip`)                        | off |
| `--frames N`  | Render N frames and exit (headless smoke test)            | run forever |
| `--fps`       | Show the measured frame rate in the window title          | off |
| `--screenshot P` | Write a BMP of the last frame to P, then exit          | off |
| `--trace P`   | Write an instruction trace to P (`-` means stdout)        | off |
| `--bench N`   | Run N cycles headless, print cycles/s and exit            | off |
| `--palette N` | Palette: `white`, `green`, `amber` or `blue`              | white |
| `--crt`       | Draw a CRT scanline overlay                               | off |
| `--record-audio P` | Write the audio output to a mono 16-bit WAV file     | off |
| `--debug`     | Start the terminal debugger instead of the window         | off |
| `--record-gif P` | Write an animated GIF of the run to P                  | off |
| `--record P`  | Record a deterministic input replay to P                 | off |
| `--replay P`  | Play back a replay (keys and mode come from the file)    | off |
| `--config P`  | Read defaults from P (default `~/.config/chip8/config`)   | optional |
| `--no-config` | Ignore the user config file                               | off |
| `--no-autopause` | Keep running when the window loses focus              | autopause on |
| `--rewind N`  | Frames of rewind history kept in memory, 0 disables       | 600 (10 s) |
| `--help`      | Show usage and exit                                       | — |
| `--version`   | Show the version and exit                                 | — |

Example:

```sh
./chip8 roms/IBM_Logo.ch8 --cycles 10 --scale 12
```

### Controls

| Key                  | Action                       |
|----------------------|------------------------------|
| `F11` / `Alt+Enter`  | Toggle fullscreen            |
| `Space`              | Pause / resume               |
| `Tab` (hold)         | Fast-forward (8x cycles)     |
| `N`                  | Run one frame while paused   |
| `F4`                 | Reset the machine            |
| `M`                  | Mute / unmute                |
| `F3`                 | Cycle colour palette         |
| `F2`                 | Toggle CRT scanline overlay  |
| `-` / `=`            | Volume down / up (0–4)       |
| `F5`                 | Save state                   |
| `F9`                 | Load state                   |
| `Alt+1..9`           | Save numbered state slot     |
| `Ctrl+1..9`          | Load numbered state slot     |
| `F12`                | Save a BMP screenshot        |
| `Backspace` (hold)   | Rewind                       |
| `Esc`                | Quit (or close the window)   |

### Tooling: trace, palette and benchmark

`--trace FILE` writes one line per executed instruction (`PC`, mnemonic and
operands), with XO-CHIP's double-wide `F000 NNNN` shown as a single
instruction. Use `--trace -` to print it on stdout. `F3` cycles the colour
palette at runtime and `--palette` picks one at startup; the choice also
applies to screenshots. `--bench N` runs N cycles without opening a window
and prints the emulated speed, which is handy when changing the core.
`--no-autopause` disables the default pause when the window loses focus.
`F2` or `--crt` adds a scanline overlay. `--record-audio FILE` captures
everything the sound output produces (the 440 Hz buzzer or XO-CHIP
patterns) into a mono 16-bit 44.1 kHz WAV when the emulator exits.

### Configuration

Defaults can live in `$XDG_CONFIG_HOME/chip8/config` (or
`~/.config/chip8/config`). The file uses `key = value` lines and `#`
comments:

```ini
cycles = 12
scale = 8
palette = green
volume = 3
autopause = true
rewind = 300
schip = false
xo = false
# quirk overrides: vblank, mem_inc, logic_vf, shift_vy, jump_v0
vblank = true
jump_v0 = true
# SDL scancode names for the 16 hex keys
key0 = X
keya = Z
```

Known keys: `cycles`, `scale`, `palette`, `volume`, `autopause`, `fps`,
`schip`, `xo`, `rewind`, `vblank`, `mem_inc`, `logic_vf`, `shift_vy`,
`jump_v0` and `key0`..`keyf`. Command-line flags override the file;
`--no-config` ignores it and `--config PATH` reads a different file.
Bad values and unknown keys print a warning and keep the default.

### Game controller

The first connected SDL game controller is used automatically: d-pad or
left stick for the keypad directions (2/4/6/8), `A` = 5, `B` = 0,
`X` = 9, `Y` = 7, `Start` pauses, `Back` rewinds and the right shoulder
fast-forwards. Plugging a controller in or out while the emulator runs is
handled; without one, everything falls back to the keyboard.

### Deterministic replays

`--record FILE` writes every emulated frame of the session to a replay:
the keypad state, the instruction budget used that frame, the emulator
mode, the quirk profile and the initial RNG seed, plus the ROM's size and
FNV-1a hash. `--replay FILE` ignores live input and feeds those frames
back, then exits after the last one. Because the machine is deterministic,
playback reproduces the run bit for bit (display, memory and registers):
`--record` plus `--screenshot` and the same `--replay` produce identical
BMPs. A replay refuses to start on a different ROM, so it cannot silently
play the wrong program.

Recording stops (and reports why) if you rewind, reset or load a state,
since those break the recorded timeline. Pauses are not recorded, and
`--record` and `--replay` cannot be combined. A replay file carries the
mode and quirks it was made with, so `--xo`/`--schip` and the quirk flags
do not need to be repeated on playback.

### Save states and rewind

`F5` writes `<rom_path>.state` (for example `roms/TETRIS.ch8.state`)
and `F9` loads it. The file has a versioned, explicitly laid-out format
and every field is validated before the machine is touched: a corrupt,
truncated or older file is rejected with an error and the running program
keeps going. Saving goes through a temporary file and a rename, so a
failed save never destroys the previous good state. Loading resets the
error log and the rewind history, since the old timeline no longer leads
to the loaded state.

Holding `Backspace` steps back one frame at a time through an in-memory
ring buffer of whole-machine snapshots (one per rendered frame, 60 per
second by default). Each snapshot is a full `Chip8` (about 72 KiB with the
64 KB data memory), so the default 600 frames take roughly 42 MiB;
`--rewind 3600` allocates about 254 MiB up front. Raise or lower the depth
with `--rewind N` (maximum 3600 frames) or set it to 0 to disable rewind
and save the allocation. Save states store the same machine fields, so
they survive between runs; rewind snapshots are process-local and are
never written to disk.

`Alt+1`..`Alt+9` save to `<rom_path>.state.N` and `Ctrl+1`..`Ctrl+9` load
those slots, so several positions can be kept per game. `F4` resets the
machine (same ROM, mode and quirks) and clears the rewind history.

### Terminal debugger

`./chip8 <rom> --debug` runs headless and opens a prompt with `step [n]`,
`run [frames]`, `continue`, `break ADDR`, `delete ADDR`, `breaks`,
`regs`, `disasm [ADDR] [n]`, `mem ADDR [n]`, `reset`, `help` and `quit`.
Addresses are hexadecimal. A breakpoint stops before executing the
instruction and prints its disassembly.

### GIF recording

`--record-gif FILE` writes a looping 128×64 GIF using the active palette
(4 colours, 2 cs per frame). It records rendered, unpaused frames; combine
it with `--palette` to pick the look. `F12` still writes a BMP screenshot.

### Quirk flags

Modern interpreters disagree with the original COSMAC VIP on five
ambiguous behaviors. The defaults follow the original machine; flip them
with:

| Flag            | Effect when set                          |
|-----------------|------------------------------------------|
| `--no-vblank`   | Sprites do not wait for vertical blanking |
| `--no-mem-inc`  | `FX55`/`FX65` leave `I` unchanged         |
| `--no-logic-vf` | OR/AND/XOR do not reset `VF`              |
| `--no-shift-vy` | `8XY6`/`8XYE` shift `VX` in place         |
| `--jump-vx`     | `BNNN` jumps to `NNN+VX` instead of `NNN+V0` |

## SUPER-CHIP extensions

Pass `--schip` to enable CHIP-48 / SUPER-CHIP. This also selects the
modern quirk profile described above (no vblank wait, `I` unchanged by
`FX55`/`FX65`, logic ops leave `VF` alone, shifts use `VX`, `BNNN` uses
`VX`); any explicit quirk flag still wins, regardless of argument order.

Supported instructions:

| Opcode   | Behavior                                                        |
|----------|-----------------------------------------------------------------|
| `00Cn`   | Scroll down by N logical pixels (2N physical in lores)          |
| `00FB`   | Scroll right by 4 logical pixels (8 physical in lores)          |
| `00FC`   | Scroll left by 4 logical pixels (8 physical in lores)           |
| `00FD`   | Exit the emulator                                               |
| `00FE`   | Switch to 64×32 lores (does not clear the screen)               |
| `00FF`   | Switch to 128×64 hires (does not clear the screen)              |
| `DXY0`   | 16×16 sprite in hires; no-op in lores (SUPER-CHIP 1.1)          |
| `FX30`   | Point `I` at the 10-byte big font glyph for `VX`                |
| `FX75`   | Store `V0..VX` (up to `V7`) in the HP48 flags registers        |
| `FX85`   | Load `V0..VX` (up to `V7`) from the HP48 flags registers        |

The framebuffer is physically 128×64; lores mode is drawn as 2×2 blocks,
so a mode switch keeps existing pixels on screen. Scrolling follows the
behavior used by Octo and the Timendus suite (lores scrolls of 4 logical
pixels, `00Cn` of N); the legacy HP48 two-pixel lores scroll is not
emulated. `DXY0` follows SUPER-CHIP 1.1 (hires only) without `--xo`.

`FX29` points at the big font when `--schip` is enabled and `VX` is
`0x10..0x19`; otherwise it uses the small font. `00Cn`, scrolling, big
font and the flags are no-ops (or unknown opcodes) when `--schip` is off,
so plain CHIP-8 behavior is unchanged.

## XO-CHIP extensions

`--xo` (which implies `--schip`) enables the XO-CHIP extensions: a second
drawing plane (four colours), 64 KB of data memory addressable through
`I`, a 16-bit `I` and `PC`, and pattern-based audio. With `--xo` off every
XO-CHIP opcode is an unknown instruction, so plain CHIP-8 and SCHIP
programs behave exactly as before.

| Opcode      | Behavior                                                     |
|-------------|--------------------------------------------------------------|
| `00DN`      | Scroll up by N logical pixels (2N physical in lores)         |
| `5XY2`      | Save `VX..VY` to memory starting at `I`; order preserved, no `I` increment |
| `5XY3`      | Load `VX..VY` from memory starting at `I`; order preserved, no `I` increment |
| `F000 NNNN` | Load `I` with a 16-bit address (double-wide instruction)      |
| `FN01`      | Select drawing planes by bitmask: 0, plane 1, plane 2 or both |
| `F002`      | Copy 16 bytes starting at `I` into the audio pattern buffer    |
| `FX3A`      | Set the audio pattern pitch from `VX`                        |

XO-CHIP also changes some existing instructions: conditional skips step
over the whole 4-byte `F000 NNNN`; `00E0`, `DXYN` and the scroll
instructions only affect the selected plane(s); `00FE`/`00FF` clear the
screen when switching mode; `FX75`/`FX85` cover all 16 flags; `DXY0` draws
16×16 in lores too; and `FX30` addresses glyphs `0`-`F`.

Plane 1 is drawn white, plane 2 cyan, and overlaps yellow. Audio patterns
are 16 bytes (128 one-bit samples) played at
`4000·2^((pitch-64)/48)` Hz while the buzzer runs; the default pattern is
silent. Jumps and calls still encode 12-bit addresses, so the extra memory
is mainly for sprites, fonts and audio data. Save states grow to about
72 KiB, and rewind memory scales with it.

## Key mapping

The CHIP-8 hex keypad on a standard QWERTY keyboard:

```
CHIP-8:   1 2 3 C        Keyboard:  1 2 3 4
          4 5 6 D                  Q W E R
          7 8 9 E                  A S D F
          A 0 B F                  Z X C V
```

## Bundled game: CATCH

An original mini-game included as a working example:

```sh
python3 games/assemble.py   # rebuilds games/catch.ch8 from the source
./chip8 games/catch.ch8
```

![CATCH running](docs/screenshot-catch.png)

A ball falls from the top; move the paddle under it with `A`/`D`
(CHIP-8 keys 7/9). A catch beeps and adds a point (score at the top
right); a miss beeps longer. Endless. `tests/test_catch.c` plays the
game headless: catch, miss, paddle movement and score rendering.

## Getting ROMs

No third-party ROMs are included (see `roms/README.md`). Good sources:

- [CHIP-8 Archive](https://johnearnest.github.io/chip8Archive/) — CC0,
  with previews and control notes for each program
- [Public domain pack](https://archive.org/details/Chip-8RomsThatAreInThePublicDomain)

SUPER-CHIP programs need `--schip`; XO-CHIP programs need `--xo`.

## Tests

```sh
make test
```

This always runs the bundled tests: `tests/test_errors.c` (error
handling, dedup, 12-bit PC wrap, ROM loading), `tests/test_extensions.c`
(the CHIP-48/SUPER-CHIP instructions), `tests/test_xochip.c` (the XO-CHIP
instructions and plane behaviour), `tests/test_disasm.c` (every opcode
family plus the XO double-wide form), `tests/test_state.c` (save-state
roundtrip and corrupt-file rejection, rewind ring buffer),
`tests/test_input.c` (keyboard shortcut mapping), `tests/test_config.c`
(the user config and key remapping), `tests/test_replay.c` (recording,
corruption rejection, ROM fingerprinting and bit-exact playback) and
`tests/test_catch.c` (plays CATCH end to end), plus a WAV header check
through the real SDL binary. If the Timendus suite is
available it also runs every test ROM and checks the rendered
framebuffers for the suite's ok/err markers. Without the suite those
checks are reported as `SKIP`.

To run the external suite:

```sh
git clone --branch v4.3 https://github.com/Timendus/chip8-test-suite
SUITE_BIN=chip8-test-suite/bin REQUIRE_SUITE=1 make test
```

`SUITE_BIN` may also be a directory of copied `bin/*.ch8` files
(`tests/roms/`, gitignored). Every harness prints `ok`/`FAIL` lines and
exits non-zero on failure; the runner also fails on any unexpected
stderr output. CI runs the build with `-Werror`, the full suite, and the
harnesses plus an SDL smoke test under AddressSanitizer and
UndefinedBehaviorSanitizer.

## Project layout

- `src/chip8.{c,h}` — SDL-free machine core (memory, opcodes, timers)
- `src/state.{c,h}`, `src/rewind.{c,h}` — save files and the rewind ring
- `src/main.c` — CLI parsing, main loop, frame pacer
- `src/display.c`, `src/input.c`, `src/audio.c` — SDL2 front end
- `tests/` — headless harnesses, framebuffer checkers and runner
- `games/` — CATCH source, assembler and assembled ROM

## License

[MIT](LICENSE) © 2026 Ghostalex07

## Development workflow

Besides the deterministic tests, `make test` runs a seeded opcode fuzzer
(1.5 million random instructions in plain and XO-CHIP modes) and checks
machine invariants, so decoder regressions surface without a ROM. CI also
runs the harnesses and the Timendus suite under ASan/UBSan, publishes a
`gcov` coverage report, and `.github/workflows/release.yml` builds a
checksummed Linux tarball for every `v*` tag.
