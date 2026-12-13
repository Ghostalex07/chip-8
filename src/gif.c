#include "gif.h"

#include <string.h>

#include "chip8.h"

#define GIF_MAX_FRAMES 3600 /* one minute at 60 fps */
#define GIF_CLEAR 4
#define GIF_END 5
#define GIF_FIRST_CODE 6
#define GIF_HASH_SIZE 8192

static void put_raw(GifRecorder *gif, uint8_t byte)
{
    if (gif->failed) {
        return;
    }
    if (fputc(byte, gif->file) == EOF) {
        gif->failed = true;
    }
}

static void put_byte(GifRecorder *gif, uint8_t byte)
{
    if (gif->failed) {
        return;
    }
    if (gif->block_len == (int)sizeof gif->block) {
        if (fputc(gif->block_len, gif->file) == EOF ||
            fwrite(gif->block, 1, sizeof gif->block, gif->file) !=
                sizeof gif->block) {
            gif->failed = true;
            return;
        }
        gif->block_len = 0;
    }
    gif->block[gif->block_len++] = byte;
}

static void flush_block(GifRecorder *gif)
{
    if (gif->failed) {
        return;
    }
    if (gif->block_len > 0) {
        if (fputc(gif->block_len, gif->file) == EOF ||
            fwrite(gif->block, 1, (size_t)gif->block_len, gif->file) !=
                (size_t)gif->block_len) {
            gif->failed = true;
        }
        gif->block_len = 0;
    }
    if (!gif->failed && fputc(0, gif->file) == EOF) { /* block terminator */
        gif->failed = true;
    }
}

static void put_code(GifRecorder *gif, unsigned code, int size)
{
    gif->bit_buffer |= (uint32_t)code << gif->bit_count;
    gif->bit_count += size;
    while (gif->bit_count >= 8) {
        put_byte(gif, (uint8_t)(gif->bit_buffer & 0xFF));
        gif->bit_buffer >>= 8;
        gif->bit_count -= 8;
    }
}

static void flush_bits(GifRecorder *gif)
{
    if (gif->bit_count > 0) {
        put_byte(gif, (uint8_t)(gif->bit_buffer & 0xFF));
        gif->bit_buffer = 0;
        gif->bit_count = 0;
    }
}

static void write_u16(GifRecorder *gif, unsigned value)
{
    put_raw(gif, (uint8_t)(value & 0xFF));
    put_raw(gif, (uint8_t)((value >> 8) & 0xFF));
}

static void write_bytes(GifRecorder *gif, const uint8_t *bytes, size_t size)
{
    for (size_t k = 0; k < size; k++) {
        put_raw(gif, bytes[k]);
    }
}

/* Compresses one frame with the 4-colour GIF LZW dialect. */
static void encode_frame(GifRecorder *gif, const uint8_t *framebuffer)
{
    static int32_t keys[GIF_HASH_SIZE];
    static uint16_t codes[GIF_HASH_SIZE];
    const int pixels = CHIP8_SCREEN_WIDTH * CHIP8_SCREEN_HEIGHT;
    int next_code = GIF_FIRST_CODE;
    int code_size = 3;
    unsigned current;

    for (int k = 0; k < GIF_HASH_SIZE; k++) {
        keys[k] = -1;
    }
    put_raw(gif, 2); /* minimum code size: 2 bits = 4 colours */
    put_code(gif, GIF_CLEAR, code_size);
    current = (unsigned)(framebuffer[0] & 0x03);

    for (int i = 1; i < pixels; i++) {
        unsigned next = (unsigned)(framebuffer[i] & 0x03);
        int32_t key = (int32_t)((current << 8) | next);
        unsigned slot = (unsigned)(key * 2654435761u) & (GIF_HASH_SIZE - 1);
        bool found = false;
        while (keys[slot] != -1) {
            if (keys[slot] == key) {
                current = codes[slot];
                found = true;
                break;
            }
            slot = (slot + 1) & (GIF_HASH_SIZE - 1);
        }
        if (found) {
            continue;
        }

        put_code(gif, current, code_size);
        if (next_code < 4096) {
            keys[slot] = key;
            codes[slot] = (uint16_t)next_code;
            next_code++;
            if (next_code > (1 << code_size) && code_size < 12) {
                code_size++;
            }
        } else {
            put_code(gif, GIF_CLEAR, code_size);
            for (int k = 0; k < GIF_HASH_SIZE; k++) {
                keys[k] = -1;
            }
            next_code = GIF_FIRST_CODE;
            code_size = 3;
        }
        current = next;
    }

    put_code(gif, current, code_size);
    put_code(gif, GIF_END, code_size);
    flush_bits(gif);
    flush_block(gif);
}

bool gif_start(GifRecorder *gif, const char *path, const uint32_t palette[4],
               int delay_centiseconds)
{
    memset(gif, 0, sizeof *gif);
    gif->delay = delay_centiseconds > 0 ? delay_centiseconds : 2;
    gif->file = fopen(path, "wb");
    if (gif->file == NULL) {
        return false;
    }

    static const char signature[6] = {'G', 'I', 'F', '8', '9', 'a'};
    write_bytes(gif, (const uint8_t *)signature, sizeof signature);
    /* Logical screen: 128x64, global colour table of 4 entries. */
    write_u16(gif, CHIP8_SCREEN_WIDTH);
    write_u16(gif, CHIP8_SCREEN_HEIGHT);
    put_raw(gif, 0xF1);
    put_raw(gif, 0); /* background index */
    put_raw(gif, 0); /* pixel aspect ratio */
    for (int k = 0; k < 4; k++) {
        put_raw(gif, (uint8_t)((palette[k] >> 16) & 0xFF));
        put_raw(gif, (uint8_t)((palette[k] >> 8) & 0xFF));
        put_raw(gif, (uint8_t)(palette[k] & 0xFF));
    }
    /* Netscape extension: loop forever. */
    static const uint8_t loop[] = {
        0x21, 0xFF, 0x0B, 'N', 'E', 'T', 'S', 'C', 'A', 'P', 'E', '2', '.',
        '0', 0x03, 0x01, 0x00, 0x00, 0x00,
    };
    write_bytes(gif, loop, sizeof loop);
    return !gif->failed;
}

bool gif_add_frame(GifRecorder *gif, const uint8_t *framebuffer)
{
    if (gif->failed || gif->frames >= GIF_MAX_FRAMES) {
        return !gif->failed;
    }
    /* Graphic control: disposal 1 (keep), no transparency. */
    static const uint8_t control[] = {0x21, 0xF9, 0x04, 0x04};
    write_bytes(gif, control, sizeof control);
    write_u16(gif, (unsigned)gif->delay);
    put_raw(gif, 0);
    put_raw(gif, 0);
    /* Image descriptor: full screen, no local colour table. */
    put_raw(gif, 0x2C);
    write_u16(gif, 0);
    write_u16(gif, 0);
    write_u16(gif, CHIP8_SCREEN_WIDTH);
    write_u16(gif, CHIP8_SCREEN_HEIGHT);
    put_raw(gif, 0);
    encode_frame(gif, framebuffer);
    gif->frames++;
    return !gif->failed;
}

bool gif_finish(GifRecorder *gif)
{
    if (gif->file == NULL) {
        return false;
    }
    if (!gif->failed && fputc(0x3B, gif->file) == EOF) {
        gif->failed = true;
    }
    if (fclose(gif->file) != 0) {
        gif->failed = true;
    }
    gif->file = NULL;
    return !gif->failed;
}
