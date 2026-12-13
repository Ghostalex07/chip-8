#include "replay.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REPLAY_MAGIC "CHIP8REP"
#define REPLAY_MAGIC_SIZE 8
#define REPLAY_VERSION 1
#define REPLAY_MAX_FRAMES 10000000u
#define REPLAY_MAX_NAME 127

#define REPLAY_FLAG_SCHIP 0x01
#define REPLAY_FLAG_XOCHIP 0x02
#define REPLAY_FLAG_VBLANK 0x04
#define REPLAY_FLAG_MEM_INC 0x08
#define REPLAY_FLAG_LOGIC_VF 0x10
#define REPLAY_FLAG_SHIFT_VY 0x20
#define REPLAY_FLAG_JUMP_V0 0x40
#define REPLAY_FLAG_ALL 0x7F

static bool write_u8(FILE *file, uint8_t value)
{
    return fputc(value, file) != EOF;
}

static bool write_u16(FILE *file, uint16_t value)
{
    return write_u8(file, (uint8_t)(value & 0xFF)) &&
           write_u8(file, (uint8_t)(value >> 8));
}

static bool write_u32(FILE *file, uint32_t value)
{
    return write_u8(file, (uint8_t)(value & 0xFF)) &&
           write_u8(file, (uint8_t)((value >> 8) & 0xFF)) &&
           write_u8(file, (uint8_t)((value >> 16) & 0xFF)) &&
           write_u8(file, (uint8_t)((value >> 24) & 0xFF));
}

static bool read_u8(FILE *file, uint8_t *value)
{
    int byte = fgetc(file);
    if (byte == EOF) {
        return false;
    }
    *value = (uint8_t)byte;
    return true;
}

static bool read_u16(FILE *file, uint16_t *value)
{
    uint8_t low;
    uint8_t high;
    if (!read_u8(file, &low) || !read_u8(file, &high)) {
        return false;
    }
    *value = (uint16_t)(low | (high << 8));
    return true;
}

static bool read_u32(FILE *file, uint32_t *value)
{
    uint8_t bytes[4];
    if (fread(bytes, 1, sizeof bytes, file) != sizeof bytes) {
        return false;
    }
    *value = (uint32_t)bytes[0] |
             ((uint32_t)bytes[1] << 8) |
             ((uint32_t)bytes[2] << 16) |
             ((uint32_t)bytes[3] << 24);
    return true;
}

static const char *base_name(const char *path)
{
    const char *slash = strrchr(path, '/');
    const char *backslash = strrchr(path, '\\');
    const char *name = path;
    if (slash != NULL) {
        name = slash + 1;
    }
    if (backslash != NULL && backslash + 1 > name) {
        name = backslash + 1;
    }
    return name;
}

static bool rom_fingerprint(const char *path, uint32_t *size, uint32_t *hash)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        fprintf(stderr, "Could not open ROM '%s': %s\n", path, strerror(errno));
        return false;
    }

    uint32_t total = 0;
    uint32_t digest = 2166136261u; /* FNV-1a 32 */
    uint8_t buffer[4096];
    size_t got;
    while ((got = fread(buffer, 1, sizeof buffer, file)) > 0) {
        for (size_t k = 0; k < got; k++) {
            digest ^= buffer[k];
            digest *= 16777619u;
        }
        if (total > UINT32_MAX - (uint32_t)got) {
            fprintf(stderr, "ROM '%s' is too large to fingerprint\n", path);
            fclose(file);
            return false;
        }
        total += (uint32_t)got;
    }
    if (ferror(file)) {
        fprintf(stderr, "Could not read ROM '%s': %s\n", path, strerror(errno));
        fclose(file);
        return false;
    }
    fclose(file);

    *size = total;
    *hash = digest;
    return true;
}

static uint8_t pack_flags(const Replay *replay)
{
    uint8_t flags = 0;
    if (replay->schip) {
        flags |= REPLAY_FLAG_SCHIP;
    }
    if (replay->xochip) {
        flags |= REPLAY_FLAG_XOCHIP;
    }
    if (replay->display_waits_for_vblank) {
        flags |= REPLAY_FLAG_VBLANK;
    }
    if (replay->memory_increments_i) {
        flags |= REPLAY_FLAG_MEM_INC;
    }
    if (replay->logic_resets_vf) {
        flags |= REPLAY_FLAG_LOGIC_VF;
    }
    if (replay->shift_copies_vy) {
        flags |= REPLAY_FLAG_SHIFT_VY;
    }
    if (replay->jump_uses_v0) {
        flags |= REPLAY_FLAG_JUMP_V0;
    }
    return flags;
}

static void unpack_flags(uint8_t flags, Replay *replay)
{
    replay->schip = (flags & REPLAY_FLAG_SCHIP) != 0;
    replay->xochip = (flags & REPLAY_FLAG_XOCHIP) != 0;
    replay->display_waits_for_vblank = (flags & REPLAY_FLAG_VBLANK) != 0;
    replay->memory_increments_i = (flags & REPLAY_FLAG_MEM_INC) != 0;
    replay->logic_resets_vf = (flags & REPLAY_FLAG_LOGIC_VF) != 0;
    replay->shift_copies_vy = (flags & REPLAY_FLAG_SHIFT_VY) != 0;
    replay->jump_uses_v0 = (flags & REPLAY_FLAG_JUMP_V0) != 0;
}

bool replay_start(Replay *replay, const Chip8 *machine, const char *rom_path)
{
    memset(replay, 0, sizeof *replay);

    if (!rom_fingerprint(rom_path, &replay->rom_size, &replay->rom_hash)) {
        return false;
    }

    replay->schip = machine->schip;
    replay->xochip = machine->xochip;
    replay->display_waits_for_vblank = machine->quirks.display_waits_for_vblank;
    replay->memory_increments_i = machine->quirks.memory_increments_i;
    replay->logic_resets_vf = machine->quirks.logic_resets_vf;
    replay->shift_copies_vy = machine->quirks.shift_copies_vy;
    replay->jump_uses_v0 = machine->quirks.jump_uses_v0;
    replay->rng_state = machine->rng_state;
    snprintf(replay->rom_name, sizeof replay->rom_name, "%s", base_name(rom_path));
    return true;
}

bool replay_record_frame(Replay *replay, const Chip8 *machine, unsigned cycles)
{
    if (replay->count >= REPLAY_MAX_FRAMES) {
        fprintf(stderr, "Replay recording reached the frame limit\n");
        return false;
    }
    if (replay->count == replay->capacity) {
        uint32_t next = replay->capacity == 0 ? 1024 : replay->capacity * 2;
        if (next < replay->capacity || next > REPLAY_MAX_FRAMES) {
            next = REPLAY_MAX_FRAMES;
        }
        ReplayFrame *grown =
            realloc(replay->frames, (size_t)next * sizeof *grown);
        if (grown == NULL) {
            fprintf(stderr, "Could not grow the replay buffer\n");
            return false;
        }
        replay->frames = grown;
        replay->capacity = next;
    }

    uint16_t mask = 0;
    for (int key = 0; key < CHIP8_KEY_COUNT; key++) {
        if (machine->keys[key]) {
            mask |= (uint16_t)(1u << key);
        }
    }
    replay->frames[replay->count].keys = mask;
    replay->frames[replay->count].cycles = cycles;
    replay->count++;
    return true;
}

bool replay_save(const Replay *replay, const char *path)
{
    const size_t temp_size = strlen(path) + sizeof ".tmp";
    char *temp_path = malloc(temp_size);
    if (temp_path == NULL) {
        fprintf(stderr, "Could not allocate the replay path\n");
        return false;
    }
    snprintf(temp_path, temp_size, "%s.tmp", path);

    FILE *file = fopen(temp_path, "wb");
    if (file == NULL) {
        fprintf(stderr, "Could not open replay '%s': %s\n", temp_path,
                strerror(errno));
        free(temp_path);
        return false;
    }

    size_t name_len = strlen(replay->rom_name);
    if (name_len > REPLAY_MAX_NAME) {
        name_len = REPLAY_MAX_NAME;
    }

    bool ok = fwrite(REPLAY_MAGIC, 1, REPLAY_MAGIC_SIZE, file) ==
                  REPLAY_MAGIC_SIZE &&
              write_u8(file, REPLAY_VERSION) &&
              write_u8(file, pack_flags(replay)) &&
              write_u32(file, replay->rng_state) &&
              write_u32(file, replay->rom_size) &&
              write_u32(file, replay->rom_hash) &&
              write_u16(file, (uint16_t)name_len) &&
              fwrite(replay->rom_name, 1, name_len, file) == name_len &&
              write_u32(file, replay->count);
    for (uint32_t k = 0; ok && k < replay->count; k++) {
        ok = write_u16(file, replay->frames[k].keys) &&
             write_u32(file, replay->frames[k].cycles);
    }

    if (fclose(file) != 0) {
        ok = false;
    }
    if (ok && rename(temp_path, path) != 0) {
        fprintf(stderr, "Could not replace replay '%s': %s\n", path,
                strerror(errno));
        ok = false;
    }
    if (!ok) {
        fprintf(stderr, "Could not write replay '%s'\n", path);
        remove(temp_path);
    }
    free(temp_path);
    return ok;
}

bool replay_load(Replay *replay, const char *path)
{
    memset(replay, 0, sizeof *replay);

    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        fprintf(stderr, "Could not open replay '%s': %s\n", path,
                strerror(errno));
        return false;
    }
    if (fseek(file, 0, SEEK_END) != 0) {
        fprintf(stderr, "Could not read replay '%s'\n", path);
        fclose(file);
        return false;
    }
    long file_size = ftell(file);
    if (file_size < 0 || fseek(file, 0, SEEK_SET) != 0) {
        fprintf(stderr, "Could not measure replay '%s'\n", path);
        fclose(file);
        return false;
    }

    char magic[REPLAY_MAGIC_SIZE];
    uint8_t version = 0;
    uint8_t flags = 0;
    uint16_t name_len = 0;
    uint32_t count = 0;
    Replay loaded;
    memset(&loaded, 0, sizeof loaded);

    bool ok = fread(magic, 1, sizeof magic, file) == sizeof magic &&
              memcmp(magic, REPLAY_MAGIC, REPLAY_MAGIC_SIZE) == 0 &&
              read_u8(file, &version) && version == REPLAY_VERSION &&
              read_u8(file, &flags) && (flags & (uint8_t)~REPLAY_FLAG_ALL) == 0 &&
              read_u32(file, &loaded.rng_state) &&
              read_u32(file, &loaded.rom_size) &&
              read_u32(file, &loaded.rom_hash) &&
              read_u16(file, &name_len) && name_len <= REPLAY_MAX_NAME &&
              fread(loaded.rom_name, 1, name_len, file) == name_len &&
              read_u32(file, &count) && count <= REPLAY_MAX_FRAMES;
    loaded.rom_name[name_len] = '\0';

    long header_end = ftell(file);
    if (!ok || header_end < 0 ||
        (uint32_t)(file_size - header_end) != count * 6u) {
        if (ok) {
            fprintf(stderr, "Invalid replay '%s': wrong frame count\n", path);
        } else {
            fprintf(stderr, "Invalid replay '%s': bad magic, version or fields\n",
                    path);
        }
        fclose(file);
        return false;
    }

    if (count > 0) {
        loaded.frames = malloc((size_t)count * sizeof *loaded.frames);
        if (loaded.frames == NULL) {
            fprintf(stderr, "Could not allocate replay frames\n");
            fclose(file);
            return false;
        }
    }
    for (uint32_t k = 0; ok && k < count; k++) {
        ok = read_u16(file, &loaded.frames[k].keys) &&
             read_u32(file, &loaded.frames[k].cycles);
    }
    if (!ok || fgetc(file) != EOF) {
        fprintf(stderr, "Invalid replay '%s': truncated or trailing data\n",
                path);
        free(loaded.frames);
        fclose(file);
        return false;
    }
    fclose(file);

    unpack_flags(flags, &loaded);
    loaded.count = count;
    loaded.capacity = count;
    loaded.cursor = 0;
    *replay = loaded;
    return true;
}

bool replay_matches_rom(const Replay *replay, const char *rom_path)
{
    uint32_t size = 0;
    uint32_t hash = 0;
    if (!rom_fingerprint(rom_path, &size, &hash)) {
        return false;
    }
    if (size != replay->rom_size || hash != replay->rom_hash) {
        fprintf(stderr,
                "Replay was recorded with a different ROM '%s' "
                "(size %u, hash %08X; got size %u, hash %08X)\n",
                replay->rom_name, (unsigned)replay->rom_size,
                (unsigned)replay->rom_hash, (unsigned)size, (unsigned)hash);
        return false;
    }
    return true;
}

void replay_free(Replay *replay)
{
    free(replay->frames);
    memset(replay, 0, sizeof *replay);
}
