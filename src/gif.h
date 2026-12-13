#ifndef GIF_H
#define GIF_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

/*
 * Minimal animated-GIF writer for the 4-colour CHIP-8 framebuffer. Frames
 * are streamed to disk while recording (no frame buffer), using the GIF LZW
 * encoder and the display palette. The animation loops forever.
 */
typedef struct {
    FILE *file;
    uint8_t block[255];
    int block_len;
    uint32_t bit_buffer;
    int bit_count;
    uint32_t frames;
    int delay; /* hundredths of a second per frame */
    bool failed;
} GifRecorder;

/* Opens `path` and writes the header; `palette` is four ARGB colours. */
bool gif_start(GifRecorder *gif, const char *path, const uint32_t palette[4],
               int delay_centiseconds);

/* Appends one 128x64 frame (values 0..3). Silently caps the length. */
bool gif_add_frame(GifRecorder *gif, const uint8_t *framebuffer);

/* Writes the trailer, closes the file and reports whether every write
 * succeeded. Safe to call once. */
bool gif_finish(GifRecorder *gif);

#endif /* GIF_H */
