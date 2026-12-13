/* Tests for deterministic input replays (src/replay.c): ROM fingerprinting,
 * header and per-frame roundtrip, atomic saving, rejection of corrupt files,
 * ROM mismatch detection and bit-exact determinism when the recorded frames
 * are replayed into a second machine.
 *
 * Takes no arguments. Exit status 0 = all checks passed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "chip8.h"
#include "replay.h"

#define REPLAY_FILE "tests/.build/test.replay"
#define ROM_A "tests/.build/replay-a.ch8"
#define ROM_B "tests/.build/replay-b.ch8"

static int failures = 0;

static void check(bool ok, const char *name)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", name);
    if (!ok) {
        failures++;
    }
}

static bool write_rom(const char *path, uint8_t first)
{
    uint8_t bytes[64];
    for (size_t k = 0; k < sizeof bytes; k++) {
        bytes[k] = (uint8_t)(first + k);
    }
    FILE *file = fopen(path, "wb");
    if (file == NULL) {
        return false;
    }
    bool ok = fwrite(bytes, 1, sizeof bytes, file) == sizeof bytes;
    fclose(file);
    return ok;
}

static bool file_size(const char *path, long *size)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        return false;
    }
    bool ok = fseek(file, 0, SEEK_END) == 0;
    if (ok) {
        *size = ftell(file);
    }
    fclose(file);
    return ok;
}

static bool patch_u8(const char *path, long offset, uint8_t value)
{
    FILE *file = fopen(path, "r+b");
    if (file == NULL) {
        return false;
    }
    bool ok = fseek(file, offset, SEEK_SET) == 0 && fputc(value, file) != EOF;
    fclose(file);
    return ok;
}

static bool patch_u32(const char *path, long offset, uint32_t value)
{
    for (int k = 0; k < 4; k++) {
        if (!patch_u8(path, offset + k, (uint8_t)(value >> (8 * k)))) {
            return false;
        }
    }
    return true;
}

static bool same_frames(const Replay *a, const Replay *b)
{
    if (a->count != b->count) {
        return false;
    }
    for (uint32_t k = 0; k < a->count; k++) {
        if (a->frames[k].keys != b->frames[k].keys ||
            a->frames[k].cycles != b->frames[k].cycles) {
            return false;
        }
    }
    return true;
}

static bool same_header(const Replay *a, const Replay *b)
{
    return a->schip == b->schip && a->xochip == b->xochip &&
           a->display_waits_for_vblank == b->display_waits_for_vblank &&
           a->memory_increments_i == b->memory_increments_i &&
           a->logic_resets_vf == b->logic_resets_vf &&
           a->shift_copies_vy == b->shift_copies_vy &&
           a->jump_uses_v0 == b->jump_uses_v0 &&
           a->rng_state == b->rng_state &&
           a->rom_size == b->rom_size && a->rom_hash == b->rom_hash &&
           strcmp(a->rom_name, b->rom_name) == 0;
}

static bool same_machine(const Chip8 *a, const Chip8 *b)
{
    return memcmp(a->memory, b->memory, sizeof a->memory) == 0 &&
           memcmp(a->v, b->v, sizeof a->v) == 0 &&
           a->i == b->i && a->pc == b->pc &&
           memcmp(a->stack, b->stack, sizeof a->stack) == 0 &&
           a->sp == b->sp && a->delay_timer == b->delay_timer &&
           a->sound_timer == b->sound_timer &&
           memcmp(a->display, b->display, sizeof a->display) == 0;
}

/* Runs one frame exactly like the host: cycles, timers, frame end. */
static void run_frame(Chip8 *c, unsigned cycles)
{
    for (unsigned k = 0; k < cycles; k++) {
        chip8_cycle(c);
    }
    chip8_tick_timers(c);
    chip8_frame_end(c);
}

int main(void)
{
    if (!write_rom(ROM_A, 0x11) || !write_rom(ROM_B, 0x22)) {
        fprintf(stderr, "could not write the test ROMs\n");
        return 2;
    }

    Chip8 machine;
    chip8_init(&machine);
    chip8_enable_xochip(&machine);
    machine.quirks.display_waits_for_vblank = true;
    machine.quirks.memory_increments_i = false;
    machine.quirks.logic_resets_vf = true;
    machine.quirks.shift_copies_vy = false;
    machine.quirks.jump_uses_v0 = true;
    machine.rng_state = 0x12345678u;
    if (!chip8_load_rom(&machine, ROM_A)) {
        return 2;
    }

    Replay recording;
    check(replay_start(&recording, &machine, ROM_A), "start a recording");
    check(recording.rom_size == 64 && recording.rom_hash != 0,
          "recording fingerprints the ROM");
    check(strcmp(recording.rom_name, "replay-a.ch8") == 0,
          "recording keeps the ROM base name");

    for (int frame = 0; frame < 5; frame++) {
        uint16_t mask = (uint16_t)(1u << (frame + 2));
        for (int key = 0; key < CHIP8_KEY_COUNT; key++) {
            machine.keys[key] = (mask >> key) & 1;
        }
        unsigned cycles = (unsigned)(10 + frame * 3);
        run_frame(&machine, cycles);
        check(replay_record_frame(&recording, &machine, cycles),
              "record a frame");
    }
    check(recording.count == 5, "recording counts every frame");

    check(replay_save(&recording, REPLAY_FILE), "save a replay");
    long size = 0;
    check(file_size(REPLAY_FILE, &size) && size > 24, "replay file exists");
    check(!file_size(REPLAY_FILE ".tmp", &size),
          "atomic save leaves no temporary file behind");

    Replay loaded;
    check(replay_load(&loaded, REPLAY_FILE), "load a replay");
    check(same_header(&recording, &loaded) && same_frames(&recording, &loaded),
          "roundtrip preserves header and every frame");
    check(loaded.cursor == 0, "loading rewinds the playback cursor");

    check(replay_matches_rom(&loaded, ROM_A), "matching ROM is accepted");
    check(!replay_matches_rom(&loaded, ROM_B), "different ROM is detected");

    /* Corruption tests rebuild the good file each time. */
    check(replay_save(&recording, REPLAY_FILE), "re-save for corrupt tests");
    check(patch_u8(REPLAY_FILE, 0, 'X') &&
              !replay_load(&loaded, REPLAY_FILE),
          "bad magic is rejected");

    check(replay_save(&recording, REPLAY_FILE), "re-save for version test");
    check(patch_u8(REPLAY_FILE, 8, 99) &&
              !replay_load(&loaded, REPLAY_FILE),
          "unsupported version is rejected");

    check(replay_save(&recording, REPLAY_FILE), "re-save for truncation test");
    {
        bool truncated = false;
        if (file_size(REPLAY_FILE, &size) && size > 2) {
            size_t keep = (size_t)(size - 2);
            uint8_t *bytes = malloc(keep);
            FILE *in = fopen(REPLAY_FILE, "rb");
            if (bytes != NULL && in != NULL &&
                fread(bytes, 1, keep, in) == keep) {
                FILE *out = fopen(REPLAY_FILE, "wb");
                truncated = out != NULL &&
                            fwrite(bytes, 1, keep, out) == keep;
                if (out != NULL) {
                    fclose(out);
                }
            }
            if (in != NULL) {
                fclose(in);
            }
            free(bytes);
        }
        check(truncated && !replay_load(&loaded, REPLAY_FILE),
              "truncated replay is rejected");
    }

    check(replay_save(&recording, REPLAY_FILE), "re-save for trailing test");
    {
        FILE *file = fopen(REPLAY_FILE, "ab");
        bool appended = file != NULL && fputc(0, file) != EOF;
        if (file != NULL) {
            fclose(file);
        }
        check(appended && !replay_load(&loaded, REPLAY_FILE),
              "trailing data is rejected");
    }

    check(replay_save(&recording, REPLAY_FILE), "re-save for count test");
    {
        long count_offset = 24 + (long)strlen(recording.rom_name);
        uint32_t wrong = recording.count + 1;
        check(patch_u32(REPLAY_FILE, count_offset, wrong) &&
                  !replay_load(&loaded, REPLAY_FILE),
              "frame count larger than the file is rejected");
    }

    /* Bit-exact determinism: replay the recorded frames into a fresh machine
     * with the same mode, quirks and RNG seed. */
    Chip8 twin;
    chip8_init(&twin);
    chip8_enable_xochip(&twin);
    twin.quirks.display_waits_for_vblank = recording.display_waits_for_vblank;
    twin.quirks.memory_increments_i = recording.memory_increments_i;
    twin.quirks.logic_resets_vf = recording.logic_resets_vf;
    twin.quirks.shift_copies_vy = recording.shift_copies_vy;
    twin.quirks.jump_uses_v0 = recording.jump_uses_v0;
    twin.rng_state = recording.rng_state;
    if (!chip8_load_rom(&twin, ROM_A)) {
        return 2;
    }
    for (uint32_t k = 0; k < recording.count; k++) {
        for (int key = 0; key < CHIP8_KEY_COUNT; key++) {
            twin.keys[key] = (recording.frames[k].keys >> key) & 1;
        }
        run_frame(&twin, recording.frames[k].cycles);
    }
    check(same_machine(&machine, &twin),
          "replaying the frames reproduces the machine bit for bit");

    check(!file_size(REPLAY_FILE ".tmp", &size),
          "expected failure modes leave no temporary file");

    replay_free(&loaded);
    replay_free(&recording);
    replay_free(&loaded); /* safe to free twice */
    remove(REPLAY_FILE);
    remove(ROM_A);
    remove(ROM_B);

    if (failures == 0) {
        printf("all replay checks passed\n");
        return 0;
    }
    printf("%d replay check(s) failed\n", failures);
    return 1;
}
