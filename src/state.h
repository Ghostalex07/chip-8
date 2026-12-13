#ifndef STATE_H
#define STATE_H

#include <stdbool.h>

#include "chip8.h"

/*
 * Save states: a small, versioned binary format with an explicit field
 * layout (never a raw struct dump), so it does not depend on padding,
 * endianness or the compiler's ABI. The core stays SDL-free; the host
 * decides where the file lives.
 *
 * Layout (little endian, version 3):
 *   "CHIP8ST1" (8 bytes) | version u8 | memory 65536 | V 16 | I u16 |
 *   PC u16 | reserved u32 | stack 16*u16 | SP u8 | delay u8 | sound u8 |
 *   display 8192 (0..3 plane bitmask) | keys 16 (one 0/1 byte each) |
 *   waiting_for_key u8 | waiting_key u8 (0xFF = none) | waiting_for_frame u8 |
 *   quirk bits u8 | rng u32 | schip u8 | hires u8 | exit u8 | flags 16 |
 *   plane_mask u8 | xochip u8 | audio_pitch u8 | audio_pattern 16
 *
 * Saving goes through "<path>.tmp" and a rename, so a failed save never
 * destroys the previous good state. Loading validates magic, version and
 * every range before touching the machine, so a corrupt file leaves the
 * running emulator untouched.
 */

/* Writes the whole machine (memory included, error log excluded) to path.
 * Returns false and prints an English error to stderr on failure. */
bool chip8_save_state(const Chip8 *chip8, const char *path);

/* Replaces the machine state from path. Returns false and leaves chip8
 * untouched if the file is missing, truncated, corrupt or from another
 * version. The deduplication error log is reset. */
bool chip8_load_state(Chip8 *chip8, const char *path);

#endif /* STATE_H */
