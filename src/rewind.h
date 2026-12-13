#ifndef REWIND_H
#define REWIND_H

#include <stdbool.h>

#include "chip8.h"

/*
 * Ring buffer of whole-machine snapshots. The host pushes one snapshot per
 * frame (when not paused and not already rewinding); holding the rewind key
 * pops them one by one. Snapshots are in-process copies, never disk files:
 * the buffer is a video-tape of the last capacity frames.
 */
typedef struct {
    Chip8 *frames;
    int capacity;
    int count; /* snapshots currently stored */
    int next;  /* slot where the next push writes */
} Rewind;

/* Allocates the ring buffer. capacity <= 0 disables rewind (init succeeds
 * with no buffer). Returns false only on allocation failure. */
bool rewind_init(Rewind *rewind, int capacity);

/* Frees the buffer and leaves the ring empty. */
void rewind_close(Rewind *rewind);

/* Stores a copy of chip8, overwriting the oldest snapshot when full. */
void rewind_push(Rewind *rewind, const Chip8 *chip8);

/* True when at least one snapshot can be popped. */
bool rewind_available(const Rewind *rewind);

/* Removes and returns the most recent snapshot. */
bool rewind_pop(Rewind *rewind, Chip8 *chip8);

/* Drops every snapshot (e.g. after loading a save state). */
void rewind_clear(Rewind *rewind);

#endif /* REWIND_H */
