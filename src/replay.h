#ifndef REPLAY_H
#define REPLAY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "chip8.h"

/*
 * Deterministic input replays. A replay stores the machine configuration
 * (extension mode and quirks), the initial PRNG state, a fingerprint of the
 * ROM, and the key mask plus effective cycle count of every emulated frame.
 * Replaying it with the same ROM reproduces the run bit for bit, which makes
 * demos and bug reports reproducible without shipping a video.
 *
 * The format is versioned and explicit (little endian); it is never a raw
 * struct dump. Saving goes through "<path>.tmp" and a rename.
 */

typedef struct {
    uint16_t keys;   /* bit k = hex key k held during the frame */
    uint32_t cycles; /* instructions executed in the frame (fast-forward aware) */
} ReplayFrame;

typedef struct {
    bool schip;
    bool xochip;
    bool display_waits_for_vblank;
    bool memory_increments_i;
    bool logic_resets_vf;
    bool shift_copies_vy;
    bool jump_uses_v0;
    uint32_t rng_state;
    uint32_t rom_size;
    uint32_t rom_hash; /* FNV-1a 32 of the ROM bytes */
    char rom_name[128];
    ReplayFrame *frames;
    uint32_t count;
    uint32_t capacity;
    size_t cursor; /* next frame to play */
} Replay;

/* Captures the machine configuration and ROM fingerprint. Returns false and
 * prints an English error if the ROM cannot be measured. */
bool replay_start(Replay *replay, const Chip8 *machine, const char *rom_path);

/* Appends one emulated frame. Grows the frame array as needed; returns false
 * on allocation failure (the recording can be stopped with replay_free). */
bool replay_record_frame(Replay *replay, const Chip8 *machine, unsigned cycles);

/* Writes the replay atomically. Returns false on I/O failure. */
bool replay_save(const Replay *replay, const char *path);

/* Loads and validates a replay file. On failure returns false and leaves the
 * replay empty; corrupt files never expose partial data. */
bool replay_load(Replay *replay, const char *path);

/* Checks the ROM at path against the stored size and hash. */
bool replay_matches_rom(const Replay *replay, const char *rom_path);

/* Frees the frame array and clears the header fields. Safe on a zeroed
 * struct and safe to call more than once. */
void replay_free(Replay *replay);

#endif /* REPLAY_H */
