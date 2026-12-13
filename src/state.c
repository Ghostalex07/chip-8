#include "state.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STATE_MAGIC "CHIP8ST1"
#define STATE_MAGIC_SIZE 8
#define STATE_VERSION 3

/* Quirk bits inside the single serialized byte. */
#define QUIRK_SHIFT_VY 0x01
#define QUIRK_MEM_INC 0x02
#define QUIRK_LOGIC_VF 0x04
#define QUIRK_JUMP_V0 0x08
#define QUIRK_VBLANK 0x10
#define QUIRK_ALL 0x1F

static bool write_bytes(FILE *file, const void *data, size_t size)
{
    return fwrite(data, 1, size, file) == size;
}

static bool read_bytes(FILE *file, void *data, size_t size)
{
    return fread(data, 1, size, file) == size;
}

static bool write_u8(FILE *file, uint8_t value)
{
    return write_bytes(file, &value, 1);
}

static bool write_u16(FILE *file, uint16_t value)
{
    uint8_t bytes[2] = {
        (uint8_t)(value & 0xFF),
        (uint8_t)((value >> 8) & 0xFF),
    };
    return write_bytes(file, bytes, sizeof bytes);
}

static bool write_u32(FILE *file, uint32_t value)
{
    uint8_t bytes[4] = {
        (uint8_t)(value & 0xFF),
        (uint8_t)((value >> 8) & 0xFF),
        (uint8_t)((value >> 16) & 0xFF),
        (uint8_t)((value >> 24) & 0xFF),
    };
    return write_bytes(file, bytes, sizeof bytes);
}

static bool read_u8(FILE *file, uint8_t *value)
{
    return read_bytes(file, value, 1);
}

static bool read_u16(FILE *file, uint16_t *value)
{
    uint8_t bytes[2];
    if (!read_bytes(file, bytes, sizeof bytes)) {
        return false;
    }
    *value = (uint16_t)(bytes[0] | (bytes[1] << 8));
    return true;
}

static bool read_u32(FILE *file, uint32_t *value)
{
    uint8_t bytes[4];
    if (!read_bytes(file, bytes, sizeof bytes)) {
        return false;
    }
    *value = (uint32_t)bytes[0] |
             ((uint32_t)bytes[1] << 8) |
             ((uint32_t)bytes[2] << 16) |
             ((uint32_t)bytes[3] << 24);
    return true;
}

static uint8_t pack_quirks(const Chip8Quirks *quirks)
{
    uint8_t bits = 0;
    if (quirks->shift_copies_vy) {
        bits |= QUIRK_SHIFT_VY;
    }
    if (quirks->memory_increments_i) {
        bits |= QUIRK_MEM_INC;
    }
    if (quirks->logic_resets_vf) {
        bits |= QUIRK_LOGIC_VF;
    }
    if (quirks->jump_uses_v0) {
        bits |= QUIRK_JUMP_V0;
    }
    if (quirks->display_waits_for_vblank) {
        bits |= QUIRK_VBLANK;
    }
    return bits;
}

static bool unpack_quirks(uint8_t bits, Chip8Quirks *quirks)
{
    if ((bits & (uint8_t)~QUIRK_ALL) != 0) {
        return false;
    }
    quirks->shift_copies_vy = (bits & QUIRK_SHIFT_VY) != 0;
    quirks->memory_increments_i = (bits & QUIRK_MEM_INC) != 0;
    quirks->logic_resets_vf = (bits & QUIRK_LOGIC_VF) != 0;
    quirks->jump_uses_v0 = (bits & QUIRK_JUMP_V0) != 0;
    quirks->display_waits_for_vblank = (bits & QUIRK_VBLANK) != 0;
    return true;
}

bool chip8_save_state(const Chip8 *chip8, const char *path)
{
    /* Write to a temporary file and rename it over the target only when
     * every byte made it to disk: a failed save must not destroy the
     * previous good state. */
    const size_t temp_size = strlen(path) + sizeof ".tmp";
    char *temp_path = malloc(temp_size);
    if (temp_path == NULL) {
        fprintf(stderr, "Could not allocate the state file path\n");
        return false;
    }
    snprintf(temp_path, temp_size, "%s.tmp", path);

    FILE *file = fopen(temp_path, "wb");
    if (file == NULL) {
        fprintf(stderr, "Could not open state file '%s' for writing: %s\n",
                temp_path, strerror(errno));
        free(temp_path);
        return false;
    }

    bool ok = write_bytes(file, STATE_MAGIC, STATE_MAGIC_SIZE) &&
              write_u8(file, STATE_VERSION) &&
              write_bytes(file, chip8->memory, sizeof chip8->memory) &&
              write_bytes(file, chip8->v, sizeof chip8->v) &&
              write_u16(file, chip8->i) &&
              write_u16(file, chip8->pc) &&
              write_u32(file, 0); /* reserved for future stack extensions */
    for (int entry = 0; ok && entry < CHIP8_STACK_DEPTH; entry++) {
        ok = write_u16(file, chip8->stack[entry]);
    }
    ok = ok &&
         write_u8(file, chip8->sp) &&
         write_u8(file, chip8->delay_timer) &&
         write_u8(file, chip8->sound_timer) &&
         write_bytes(file, chip8->display, sizeof chip8->display);
    for (int key = 0; ok && key < CHIP8_KEY_COUNT; key++) {
        ok = write_u8(file, chip8->keys[key] ? 1 : 0);
    }
    ok = ok &&
         write_u8(file, chip8->waiting_for_key ? 1 : 0) &&
         write_u8(file, chip8->waiting_key >= 0 &&
                         chip8->waiting_key < CHIP8_KEY_COUNT
                     ? (uint8_t)chip8->waiting_key
                     : 0xFF) &&
         write_u8(file, chip8->waiting_for_frame ? 1 : 0) &&
         write_u8(file, pack_quirks(&chip8->quirks)) &&
         write_u32(file, chip8->rng_state) &&
         write_u8(file, chip8->schip ? 1 : 0) &&
         write_u8(file, chip8->hires ? 1 : 0) &&
         write_u8(file, chip8->exit_requested ? 1 : 0) &&
         write_bytes(file, chip8->flags, sizeof chip8->flags) &&
         write_u8(file, chip8->plane_mask) &&
         write_u8(file, chip8->xochip ? 1 : 0) &&
         write_u8(file, chip8->audio_pitch) &&
         write_bytes(file, chip8->audio_pattern, sizeof chip8->audio_pattern);

    if (fclose(file) != 0) {
        ok = false;
    }
    if (ok && rename(temp_path, path) != 0) {
        fprintf(stderr, "Could not replace state file '%s': %s\n",
                path, strerror(errno));
        ok = false;
    }
    if (!ok) {
        fprintf(stderr, "Could not write state file '%s'\n", path);
        remove(temp_path);
        free(temp_path);
        return false;
    }
    free(temp_path);
    return true;
}

bool chip8_load_state(Chip8 *chip8, const char *path)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        fprintf(stderr, "Could not open state file '%s': %s\n",
                path, strerror(errno));
        return false;
    }

    char magic[STATE_MAGIC_SIZE];
    uint8_t version = 0;
    if (!read_bytes(file, magic, sizeof magic) ||
        memcmp(magic, STATE_MAGIC, STATE_MAGIC_SIZE) != 0) {
        fprintf(stderr, "Invalid state file '%s': bad magic\n", path);
        fclose(file);
        return false;
    }
    if (!read_u8(file, &version) || version != STATE_VERSION) {
        fprintf(stderr, "Invalid state file '%s': unsupported version %u\n",
                path, (unsigned)version);
        fclose(file);
        return false;
    }

    /* Read into a copy so a failure never leaves a half-loaded machine. */
    Chip8 loaded = *chip8;
    uint8_t waiting_for_key = 0;
    uint8_t waiting_key = 0xFF;
    uint8_t waiting_for_frame = 0;
    uint8_t quirk_bits = 0;
    uint8_t schip = 0;
    uint8_t hires = 0;
    uint8_t exit_requested = 0;
    uint8_t xochip = 0;
    uint8_t plane_mask = 0;
    uint8_t audio_pitch = 0;
    uint8_t key_bytes[CHIP8_KEY_COUNT];
    uint32_t reserved = 0;

    bool ok = read_bytes(file, loaded.memory, sizeof loaded.memory) &&
              read_bytes(file, loaded.v, sizeof loaded.v) &&
              read_u16(file, &loaded.i) &&
              read_u16(file, &loaded.pc) &&
              read_u32(file, &reserved);
    for (int entry = 0; ok && entry < CHIP8_STACK_DEPTH; entry++) {
        ok = read_u16(file, &loaded.stack[entry]);
    }
    ok = ok &&
         read_u8(file, &loaded.sp) &&
         read_u8(file, &loaded.delay_timer) &&
         read_u8(file, &loaded.sound_timer) &&
         read_bytes(file, loaded.display, sizeof loaded.display) &&
         read_bytes(file, key_bytes, sizeof key_bytes) &&
         read_u8(file, &waiting_for_key) &&
         read_u8(file, &waiting_key) &&
         read_u8(file, &waiting_for_frame) &&
         read_u8(file, &quirk_bits) &&
         read_u32(file, &loaded.rng_state) &&
         read_u8(file, &schip) &&
         read_u8(file, &hires) &&
         read_u8(file, &exit_requested) &&
         read_bytes(file, loaded.flags, sizeof loaded.flags) &&
         read_u8(file, &plane_mask) &&
         read_u8(file, &xochip) &&
         read_u8(file, &audio_pitch) &&
         read_bytes(file, loaded.audio_pattern, sizeof loaded.audio_pattern);

    if (!ok) {
        fprintf(stderr, "Invalid state file '%s': truncated\n", path);
        fclose(file);
        return false;
    }
    if (fgetc(file) != EOF) {
        fprintf(stderr, "Invalid state file '%s': trailing data\n", path);
        fclose(file);
        return false;
    }
    if (fclose(file) != 0) {
        fprintf(stderr, "Could not read state file '%s'\n", path);
        return false;
    }

    if (reserved != 0) {
        fprintf(stderr, "Invalid state file '%s': bad reserved field\n", path);
        return false;
    }
    if ((xochip == 0 && loaded.pc > 0x0FFF) ||
        loaded.sp >= CHIP8_STACK_DEPTH ||
        waiting_for_key > 1 || waiting_for_frame > 1 ||
        schip > 1 || xochip > 1 || hires > 1 || exit_requested > 1 ||
        plane_mask > 3 ||
        (waiting_key >= CHIP8_KEY_COUNT && waiting_key != 0xFF) ||
        (waiting_for_key != 0 && waiting_key >= CHIP8_KEY_COUNT) ||
        (hires != 0 && schip == 0) ||
        (xochip != 0 && schip == 0) ||
        (xochip == 0 && plane_mask != 1)) {
        fprintf(stderr, "Invalid state file '%s': field out of range\n", path);
        return false;
    }
    for (int pixel = 0; pixel < CHIP8_SCREEN_WIDTH * CHIP8_SCREEN_HEIGHT; pixel++) {
        if (loaded.display[pixel] > 3) {
            fprintf(stderr, "Invalid state file '%s': field out of range\n", path);
            return false;
        }
    }
    for (int key = 0; key < CHIP8_KEY_COUNT; key++) {
        if (key_bytes[key] > 1) {
            fprintf(stderr, "Invalid state file '%s': field out of range\n", path);
            return false;
        }
        loaded.keys[key] = key_bytes[key] != 0;
    }

    loaded.waiting_for_key = waiting_for_key != 0;
    loaded.waiting_for_frame = waiting_for_frame != 0;
    loaded.waiting_key = (waiting_key == 0xFF) ? -1 : (int)waiting_key;
    loaded.schip = schip != 0;
    loaded.xochip = xochip != 0;    loaded.hires = hires != 0;
    loaded.exit_requested = exit_requested != 0;
    loaded.plane_mask = plane_mask;
    loaded.audio_pitch = audio_pitch;
    if (!unpack_quirks(quirk_bits, &loaded.quirks)) {
        fprintf(stderr, "Invalid state file '%s': bad quirk flags\n", path);
        return false;
    }

    /* Diagnostics from the previous timeline do not apply to this one. */
    loaded.error_log_count = 0;
    *chip8 = loaded;
    return true;
}
