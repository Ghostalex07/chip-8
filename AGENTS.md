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
- Save states (`src/state.c`) use a versioned, explicit little-endian
  layout, never a raw struct dump; loading validates magic, version and
  every field (including 0/1 screen and key bytes) before touching
  `Chip8`, so a corrupt file is a no-op. Saving writes `<path>.tmp` and
  renames it, so a failed save never destroys the previous state. Bump
  the version if the layout changes.
- Rewind (`src/rewind.c`) is a process-local ring buffer of `Chip8`
  copies; the host pushes one snapshot per rendered frame after
  `chip8_frame_end` and only when neither paused nor rewinding. Holding
  Backspace at the oldest snapshot freezes the machine. Loading a state
  clears the history. `--rewind 0` disables it.
- Verification: `make test` runs the bundled harnesses always
  (`tests/test_errors.c` locks the error conventions, 12-bit PC wrap,
  dedup and ROM-load failures; `tests/test_extensions.c` covers the
  SCHIP opcodes; `tests/test_state.c` covers save/load and rewind) plus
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
