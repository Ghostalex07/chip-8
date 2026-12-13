# AGENTS.md

## Stack

C99 + SDL2, plain Makefile. The machine core (`src/chip8.c`/`.h`) must
stay SDL-free so it can run headless in test harnesses.

## Make targets

- `make all` — builds `./chip8` (`-std=c99 -Wall -Wextra -pedantic -O2`)
- `make test` — builds then runs `tests/run_tests.sh`
- `make clean` — removes objects and the binary

## Conventions

- Every change ends with `make clean && make` finishing with **zero
  warnings** (CI adds `-Werror`).
- Errors go to stderr in English. Bad ROMs return false from
  `chip8_load_rom`; stack overflow/underflow and unknown opcodes print a
  message and skip the instruction instead of aborting. Each unique
  `(pc, opcode)` error prints only once (dedup log in `Chip8`), so a
  broken ROM cannot flood stderr.
- Opcode comments state the spec behavior and every quirk effect in
  place; quirks default to original COSMAC VIP (`chip8_init`).
- All five quirks live in `Chip8Quirks` and are overridable from the CLI
  (`--no-vblank`, `--no-mem-inc`, `--no-logic-vf`, `--no-shift-vy`,
  `--jump-vx` in `main.c`). The host must call `chip8_frame_end()` once
  per frame (releases a DXYN parked by `display_waits_for_vblank`) or
  the core stalls on the first draw.
- 0NNN is a silent no-op; FX1E does not touch VF; FX0A completes on key
  release. These are suite-driven decisions.
- The framebuffer is physically 128×64 (`CHIP8_SCREEN_WIDTH/HEIGHT`);
  lores is 64×32 drawn as 2×2 blocks and `Chip8.hires` selects the
  mode. DXYN in hires sets VF to the number of rows collided or clipped
  at the bottom; lores sets VF to 1/0.
- CHIP-48/SUPER-CHIP lives behind `Chip8.schip` and `--schip`
  (`chip8_enable_schip` sets the modern quirk profile). With `--schip`
  off, plain CHIP-8 behavior must stay bit-identical; `00Cn`, `00FB`,
  `00FC`, `00FD`, `00FE`, `00FF`, `FX30`, `FX75` and `FX85` are then
  no-ops or unknown-opcode reports. Mode switches never clear the
  screen; lores scrolling is 4 logical pixels (modern/Octo behavior).
- XO-CHIP lives behind `Chip8.xochip` and `--xo` (which implies SCHIP).
  It adds two drawing planes, a 64 KB memory (`CHIP8_MEMORY_SIZE`, code
  still in the low 4 KB), 16-bit I/PC, `F000 NNNN`, `5XY2/3`, `FN01`,
  `F002`, `FX3A` and `00DN`. With `--xo` off they are unknown opcodes
  (`00DN` is a silent `0NNN` no-op). XO-specific rules: skips step over
  the whole 4-byte `F000
  NNNN`; `00E0`, `DXYN` and scrolling only touch the selected planes;
  `00FE`/`00FF` clear the screen; `FX75/85` reach all 16 flags; `DXY0`
  is 16×16 in lores too. `display[]` is a plane bitmask (bit 0 = plane 1,
  bit 1 = plane 2), so plain CHIP-8 still sees 0/1 pixels.
- Save states (`src/state.c`) use a versioned, explicit little-endian
  layout, never a raw struct dump; loading validates magic, version and
  every field (including screen bytes 0..3 and key bytes 0/1) before
  touching `Chip8`, so a corrupt file is a no-op. Saving writes
  `<path>.tmp` and renames it, so a failed save never destroys the
  previous state. Bump the version if the layout changes (currently 3:
  64 KB memory plus XO plane/audio fields).
- Rewind (`src/rewind.c`) is a process-local ring buffer of `Chip8`
  copies; the host pushes one snapshot per rendered frame after
  `chip8_frame_end` and only when neither paused nor rewinding. Holding
  Backspace at the oldest snapshot freezes the machine. Loading a state
  clears the history. `--rewind 0` disables it. With the 64 KB memory a
  snapshot is ~72 KiB, so the default 600-frame buffer is ~42 MiB.
- Host features stay in the SDL layer: save slots and screenshots in
  `main.c`, BMP writing in `display.c`, volume and pattern playback in
  `audio.c`, keyboard/controller mapping in `input.c`. The core never
  learns about files, windows or game controllers.
- Tooling: `src/disasm.c` is SDL-free and returns the instruction size
  (4 for XO `F000 NNNN`); `--trace` uses it before each `chip8_cycle`.
  `--debug` runs a headless REPL (`src/debug.c`) with breakpoints and
  dumps. `--record-gif` uses the pure-C LZW encoder in `src/gif.c` with
  the active palette.
  `--bench` must run before `SDL_Init` so it stays windowless. Palettes
  and the CRT overlay live in `display.c` and also colour screenshots.
  Autopause is ignored on the dummy/offscreen video drivers so `--frames`
  runs never stall.
- `src/config.c` parses `~/.config/chip8/config` before the CLI; every
  field carries a "set" flag, CLI flags win, and bad values only warn.
  Key remapping goes through `input_set_binding` with SDL scancode names.
- `--record-audio` captures the audio callback output in RAM and writes a
  44.1 kHz mono 16-bit WAV on exit; the buffer is capped at 10 minutes.
- `src/replay.c` stores mode/quirks, the initial RNG seed, the ROM
  fingerprint and one key mask plus cycle count per emulated frame. Files
  are versioned and validated (magic, flags, exact size, frame count);
  saving is atomic. Playback ignores live input and overrides mode/quirks
  from the file; `--record` and `--replay` are mutually exclusive, and
  recording stops on rewind/reset/state-load. Keep it deterministic: never
  record host-only frames (pauses are not frames).
- Verification: `make test` runs the bundled harnesses always
  (`tests/test_errors.c` locks the error conventions, 12-bit PC wrap,
  dedup and ROM-load failures; `tests/test_extensions.c` covers the
  SCHIP opcodes; `tests/test_xochip.c` covers the XO-CHIP opcodes, planes
  and audio pattern state; `tests/test_disasm.c` covers the disassembler;
  `tests/test_state.c` covers save/load and
  rewind; `tests/test_input.c` covers the keyboard shortcuts;
  `tests/test_config.c` covers the config file; `tests/test_replay.c`
  covers recording and bit-exact playback; `tests/test_gif.c` covers the
  GIF writer; `tests/test_fuzz.c` fuzzes random opcodes) plus
  `tests/test_catch.c`, which plays the bundled game
  (`games/catch.ch8`, assembled from `games/catch.asm` by
  `games/assemble.py` on every run).
- `SUITE_BIN=<suite>/bin make test` also runs the Timendus
  chip-8-test-suite v4.3 headless (framebuffer dumps + glyph-marker
  checkers in `tests/`). Without suite ROMs those tests `SKIP` unless
  `REQUIRE_SUITE=1` (CI uses it). Suite ROMs are GPL and not bundled;
  `tests/roms/` is gitignored, as is `tests/.build/`.

## CI

`.github/workflows/ci.yml` builds with `-Werror`, runs the pinned suite,
and reruns the harnesses and an SDL dummy smoke test under
AddressSanitizer and UndefinedBehaviorSanitizer.

## Robustness and releases

- `tests/test_fuzz.c` drives random memory and keys through the core in
  plain and XO-CHIP modes and asserts structural invariants; keep it
  deterministic and fast enough for `make test`.
- CI has a `--coverage` job (`gcov`, no hard threshold) and
  `.github/workflows/release.yml` publishes `chip8` + README + LICENSE
  with a SHA-256 file on `v*` tags.
