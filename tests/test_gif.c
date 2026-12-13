/* Structural tests for the animated-GIF writer (src/gif.c): header and
 * dimensions, three frames, trailer and a bad output path. The deeper
 * block/LZW structure is checked by tests/check_gif.py in run_tests.sh.
 *
 * Takes no arguments. Exit status 0 = all checks passed. */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "chip8.h"
#include "gif.h"

#define GIF_FILE "tests/.build/gif_test.gif"

static int failures = 0;

static void check(bool ok, const char *name)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", name);
    if (!ok) {
        failures++;
    }
}

static long file_size(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        return -1;
    }
    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    fclose(file);
    return size;
}

int main(void)
{
    static const uint32_t palette[4] = {
        0xFF000000u, 0xFFFFFFFFu, 0xFF00E5FFu, 0xFFFFE14Du,
    };
    GifRecorder gif;
    check(!gif_start(&gif, "tests/.build/no-such-dir/out.gif", palette, 2),
          "an unwritable GIF path is rejected");

    check(gif_start(&gif, GIF_FILE, palette, 2), "start a GIF");
    uint8_t frame[CHIP8_SCREEN_WIDTH * CHIP8_SCREEN_HEIGHT];
    for (int capture = 0; capture < 3; capture++) {
        memset(frame, capture, sizeof frame);
        check(gif_add_frame(&gif, frame), "append a frame");
    }
    check(gif_finish(&gif), "finish the GIF");

    long size = file_size(GIF_FILE);
    check(size > 100, "GIF file has content");

    FILE *file = fopen(GIF_FILE, "rb");
    if (file == NULL) {
        check(false, "reopen the GIF");
    } else {
        unsigned char head[10];
        bool head_ok = fread(head, 1, sizeof head, file) == sizeof head;
        bool dims = head_ok && head[6] == 0x80 && head[7] == 0x00 &&
                    head[8] == 0x40 && head[9] == 0x00;
        bool signature_ok = head_ok && memcmp(head, "GIF89a", 6) == 0;
        bool trailer_ok = fseek(file, -1, SEEK_END) == 0 && fgetc(file) == 0x3B;
        fclose(file);
        check(signature_ok && dims, "GIF header says 128x64");
        check(trailer_ok, "GIF ends with a trailer");
    }

    if (failures == 0) {
        printf("all GIF checks passed\n");
        return 0;
    }
    printf("%d GIF check(s) failed\n", failures);
    return 1;
}
