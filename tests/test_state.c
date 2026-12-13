/* Tests for save states (src/state.c) and the rewind ring buffer
 * (src/rewind.c): field-exact roundtrip, validation of magic/version/
 * truncation/trailing data/range, a failed load leaving the machine
 * untouched, and ring-buffer ordering/overwrite/clear.
 *
 * Takes no arguments. Exit status 0 = all checks passed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "chip8.h"
#include "rewind.h"
#include "state.h"

#define STATE_FILE "tests/.build/state_test.bin"

/* Field offsets of the version-3 layout (see src/state.h). Keeping them
 * here turns an accidental layout change without a version bump into a
 * test failure instead of silently unreadable old states. */
#define STATE_FILE_SIZE 73858
#define OFF_VERSION 8
#define OFF_PC 65563
#define OFF_RESERVED 65565
#define OFF_SP 65601
#define OFF_DISPLAY 65604
#define OFF_KEYS 73796
#define OFF_WAITING_FOR_KEY 73812
#define OFF_WAITING_KEY 73813
#define OFF_WAITING_FOR_FRAME 73814
#define OFF_QUIRKS 73815
#define OFF_SCHIP 73820
#define OFF_HIRES 73821
#define OFF_EXIT 73822
#define OFF_PLANE 73839
#define OFF_XO 73840

static int failures = 0;

static void check(bool ok, const char *name)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", name);
    if (!ok) {
        failures++;
    }
}

static bool file_exists(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        return false;
    }
    fclose(file);
    return true;
}

static bool patch_u8(long offset, uint8_t value)
{
    FILE *file = fopen(STATE_FILE, "r+b");
    if (file == NULL) {
        return false;
    }
    bool ok = fseek(file, offset, SEEK_SET) == 0 &&
              fputc(value, file) != EOF;
    fclose(file);
    return ok;
}

static bool patch_u16(long offset, uint16_t value)
{
    return patch_u8(offset, (uint8_t)(value & 0xFF)) &&
           patch_u8(offset + 1, (uint8_t)((value >> 8) & 0xFF));
}

/* Saves the original state, then checks that a patched file is rejected
 * and that the target machine keeps its sentinel values. */
static void expect_rejected(const char *name, long offset, uint8_t value,
                            const Chip8 *original, Chip8 *target)
{
    bool saved = chip8_save_state(original, STATE_FILE);
    bool patched = saved && patch_u8(offset, value);
    bool rejected = patched && !chip8_load_state(target, STATE_FILE);
    check(saved && patched && rejected, name);
    check(target->v[0] == 0x5A && target->pc == 0x0222,
          "rejected state leaves the machine untouched");
}

static bool same_quirks(const Chip8Quirks *a, const Chip8Quirks *b)
{
    return a->shift_copies_vy == b->shift_copies_vy &&
           a->memory_increments_i == b->memory_increments_i &&
           a->logic_resets_vf == b->logic_resets_vf &&
           a->jump_uses_v0 == b->jump_uses_v0 &&
           a->display_waits_for_vblank == b->display_waits_for_vblank;
}

/* Compares everything the format promises to preserve. */
static bool same_machine(const Chip8 *a, const Chip8 *b)
{
    return memcmp(a->memory, b->memory, sizeof a->memory) == 0 &&
           memcmp(a->v, b->v, sizeof a->v) == 0 &&
           a->i == b->i && a->pc == b->pc &&
           memcmp(a->stack, b->stack, sizeof a->stack) == 0 &&
           a->sp == b->sp &&
           a->delay_timer == b->delay_timer &&
           a->sound_timer == b->sound_timer &&
           memcmp(a->display, b->display, sizeof a->display) == 0 &&
           memcmp(a->keys, b->keys, sizeof a->keys) == 0 &&
           a->waiting_for_key == b->waiting_for_key &&
           a->waiting_key == b->waiting_key &&
           a->waiting_for_frame == b->waiting_for_frame &&
           same_quirks(&a->quirks, &b->quirks) &&
           a->rng_state == b->rng_state &&
           a->schip == b->schip && a->xochip == b->xochip &&
           a->hires == b->hires &&
           a->exit_requested == b->exit_requested &&
           memcmp(a->flags, b->flags, sizeof a->flags) == 0 &&
           a->plane_mask == b->plane_mask &&
           a->audio_pitch == b->audio_pitch &&
           memcmp(a->audio_pattern, b->audio_pattern,
                  sizeof a->audio_pattern) == 0;
}

/* Fills every serialized field with a distinctive value. */
static void fill_machine(Chip8 *c)
{
    chip8_init(c);
    chip8_enable_schip(c);
    for (int i = 0; i < CHIP8_MEMORY_SIZE; i++) {
        c->memory[i] = (uint8_t)(i * 37 + 11);
    }
    for (int i = 0; i < CHIP8_REGISTER_COUNT; i++) {
        c->v[i] = (uint8_t)(i * 17 + 3);
    }
    c->i = 0x0ABC;
    c->pc = 0x0342;
    for (int i = 0; i < CHIP8_STACK_DEPTH; i++) {
        c->stack[i] = (uint16_t)(0x100 + i * 0x21);
    }
    c->sp = 5;
    c->delay_timer = 42;
    c->sound_timer = 7;
    for (int i = 0; i < CHIP8_SCREEN_WIDTH * CHIP8_SCREEN_HEIGHT; i++) {
        c->display[i] = (uint8_t)(i % 5 == 0);
    }
    for (int i = 0; i < CHIP8_KEY_COUNT; i++) {
        c->keys[i] = (i % 3) == 0;
    }
    c->waiting_for_key = true;
    c->waiting_key = 0xB;
    c->waiting_for_frame = true;
    c->quirks.shift_copies_vy = true;
    c->quirks.memory_increments_i = false;
    c->quirks.logic_resets_vf = true;
    c->quirks.jump_uses_v0 = false;
    c->quirks.display_waits_for_vblank = true;
    c->rng_state = 0xDEADBEEF;
    c->schip = true;
    c->hires = true;
    c->exit_requested = true;
    for (int i = 0; i < CHIP8_FLAG_COUNT; i++) {
        c->flags[i] = (uint8_t)(0xF0 | i);
    }
    c->plane_mask = 0x01;
    c->audio_pitch = 0xC8;
    for (int i = 0; i < 16; i++) {
        c->audio_pattern[i] = (uint8_t)(0xA5 ^ i);
    }
}

int main(void)
{
    Chip8 original;
    fill_machine(&original);

    check(chip8_save_state(&original, STATE_FILE), "save state to disk");
    check(!file_exists(STATE_FILE ".tmp"),
          "atomic save leaves no temporary file behind");

    /* The golden size and header catch a layout change without a version
     * bump, which the roundtrip alone would not notice. */
    FILE *f = fopen(STATE_FILE, "rb");
    if (f == NULL) {
        check(false, "reopen the saved state");
    } else {
        char magic[8] = {0};
        bool read_ok = fread(magic, 1, sizeof magic, f) == sizeof magic;
        bool version_ok = false;
        if (read_ok && fseek(f, OFF_VERSION, SEEK_SET) == 0) {
            version_ok = fgetc(f) == 3;
        }
        long size = -1;
        if (fseek(f, 0, SEEK_END) == 0) {
            size = ftell(f);
        }
        fclose(f);
        check(memcmp(magic, "CHIP8ST1", 8) == 0 && version_ok &&
                  size == STATE_FILE_SIZE,
              "golden layout (magic, version 3, size)");
    }

    Chip8 loaded;
    chip8_init(&loaded);
    check(chip8_load_state(&loaded, STATE_FILE), "load state from disk");
    check(same_machine(&original, &loaded),
          "roundtrip preserves memory, registers, screen, quirks and flags");
    check(loaded.error_log_count == 0, "loading resets the error log");

    /* I is a plain 16-bit register: FX1E and the VIP FX55/FX65 increment
     * can push it past 0x0FFF, so that state must roundtrip too. */
    Chip8 high_i;
    fill_machine(&high_i);
    high_i.i = 0x1010;
    check(chip8_save_state(&high_i, STATE_FILE) &&
              chip8_load_state(&loaded, STATE_FILE) && loaded.i == 0x1010,
          "roundtrip keeps an I register above 0x0FFF");

    /* XO-CHIP adds a 16-bit PC and plane/audio state; all of it must
     * roundtrip, including a PC above the plain 12-bit range. */
    Chip8 xo;
    fill_machine(&xo);
    chip8_enable_xochip(&xo);
    xo.pc = 0x1234;
    xo.plane_mask = 3;
    xo.audio_pitch = 0x10;
    xo.display[0] = 3;
    check(chip8_save_state(&xo, STATE_FILE) &&
              chip8_load_state(&loaded, STATE_FILE) &&
              same_machine(&xo, &loaded),
          "roundtrip preserves XO-CHIP planes, audio and 16-bit PC");

    /* A failed load must not modify the running machine. */
    Chip8 untouched;
    fill_machine(&untouched);
    untouched.v[0] = 0x5A;
    untouched.pc = 0x0222;
    check(!chip8_load_state(&untouched, "tests/.build/does-not-exist.bin"),
          "missing file is rejected");

    /* Corrupt magic. */
    check(chip8_save_state(&original, STATE_FILE), "re-save for magic test");
    f = fopen(STATE_FILE, "r+b");
    if (f == NULL) {
        check(false, "reopen state file to corrupt the magic");
    } else {
        fputc('X', f);
        fclose(f);
        check(!chip8_load_state(&untouched, STATE_FILE),
              "bad magic is rejected");
    }

    /* Bad version. */
    expect_rejected("unsupported version is rejected", OFF_VERSION, 99,
                    &original, &untouched);

    /* Truncated file. */
    check(chip8_save_state(&original, STATE_FILE), "re-save for truncation test");
    f = fopen(STATE_FILE, "wb");
    if (f == NULL) {
        check(false, "create truncated state file");
    } else {
        static const uint8_t head[40] = {
            'C', 'H', 'I', 'P', '8', 'S', 'T', '1', 3,
        };
        fwrite(head, 1, sizeof head, f);
        fclose(f);
        check(!chip8_load_state(&untouched, STATE_FILE),
              "truncated file is rejected");
    }

    /* Trailing data. */
    check(chip8_save_state(&original, STATE_FILE), "re-save for trailing test");
    f = fopen(STATE_FILE, "ab");
    if (f == NULL) {
        check(false, "append to state file");
    } else {
        fputc(0, f);
        fclose(f);
        check(!chip8_load_state(&untouched, STATE_FILE),
              "trailing data is rejected");
    }

    /* One rejection test per validation branch. */
    bool saved = chip8_save_state(&original, STATE_FILE);
    bool patched = saved && patch_u16(OFF_PC, 0x1000);
    check(saved && patched && !chip8_load_state(&untouched, STATE_FILE),
          "PC outside 12 bits is rejected");
    expect_rejected("stack pointer past the stack is rejected", OFF_SP, 16,
                    &original, &untouched);
    expect_rejected("nonzero reserved field is rejected", OFF_RESERVED, 1,
                    &original, &untouched);
    expect_rejected("display byte above the plane mask is rejected", OFF_DISPLAY, 4,
                    &original, &untouched);
    expect_rejected("plane mask above 3 is rejected", OFF_PLANE, 4,
                    &original, &untouched);
    expect_rejected("plane 2 without xochip is rejected", OFF_PLANE, 2,
                    &original, &untouched);
    expect_rejected("key byte other than 0/1 is rejected", OFF_KEYS, 2,
                    &original, &untouched);
    expect_rejected("unknown quirk bits are rejected", OFF_QUIRKS, 0x20,
                    &original, &untouched);
    saved = chip8_save_state(&original, STATE_FILE);
    patched = saved && patch_u8(OFF_SCHIP, 0) && patch_u8(OFF_HIRES, 1);
    check(saved && patched && !chip8_load_state(&untouched, STATE_FILE),
          "hires without schip is rejected");
    saved = chip8_save_state(&original, STATE_FILE);
    patched = saved && patch_u8(OFF_SCHIP, 0) && patch_u8(OFF_XO, 1);
    check(saved && patched && !chip8_load_state(&untouched, STATE_FILE),
          "xochip without schip is rejected");
    expect_rejected("exit flag other than 0/1 is rejected", OFF_EXIT, 2,
                    &original, &untouched);
    expect_rejected("waiting_for_frame other than 0/1 is rejected",
                    OFF_WAITING_FOR_FRAME, 2, &original, &untouched);

    saved = chip8_save_state(&original, STATE_FILE);
    patched = saved && patch_u8(OFF_WAITING_FOR_KEY, 1) &&
              patch_u8(OFF_WAITING_KEY, 0xFF);
    check(saved && patched && !chip8_load_state(&untouched, STATE_FILE),
          "waiting for key without a key is rejected");

    saved = chip8_save_state(&original, STATE_FILE);
    patched = saved && patch_u8(OFF_WAITING_FOR_KEY, 1) &&
              patch_u8(OFF_WAITING_KEY, 0x10);
    check(saved && patched && !chip8_load_state(&untouched, STATE_FILE),
          "waiting key outside the keypad is rejected");

    check(untouched.v[0] == 0x5A && untouched.pc == 0x0222,
          "failed loads leave the machine untouched");

    /* Rewind: a ring buffer that overwrites the oldest snapshot. */
    Rewind rewind;
    check(rewind_init(&rewind, 3), "rewind buffer allocates");
    check(!rewind_available(&rewind), "empty rewind buffer reports nothing");

    for (int i = 0; i < 5; i++) {
        Chip8 snapshot;
        chip8_init(&snapshot);
        snapshot.v[0] = (uint8_t)i;
        rewind_push(&rewind, &snapshot);
    }

    Chip8 got;
    bool order = true;
    for (int expected = 4; expected >= 2; expected--) {
        if (!rewind_pop(&rewind, &got) || got.v[0] != expected) {
            order = false;
        }
    }
    check(order, "rewind pops newest first and keeps the last 3 snapshots");
    check(!rewind_available(&rewind), "rewind buffer drains completely");

    rewind_push(&rewind, &original);
    check(rewind_available(&rewind), "push after drain works");
    rewind_clear(&rewind);
    check(!rewind_available(&rewind), "clear empties the buffer");
    rewind_close(&rewind);

    Rewind disabled;
    check(rewind_init(&disabled, 0), "rewind 0 is a valid disabled buffer");
    rewind_push(&disabled, &original);
    check(!rewind_available(&disabled), "disabled buffer stores nothing");
    rewind_close(&disabled);

    remove(STATE_FILE);

    if (failures == 0) {
        printf("all state/rewind tests passed\n");
        return EXIT_SUCCESS;
    }
    printf("%d state/rewind test(s) failed\n", failures);
    return EXIT_FAILURE;
}
