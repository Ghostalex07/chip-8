#include "chip8.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

/*
 * Font: the 16 hexadecimal digits, 5 bytes each (80 bytes total). Each byte
 * is one row of the sprite, with the pixels in the 4 high bits. Loaded into
 * memory at startup, at 0x050–0x09F.
 */
static const uint8_t chip8_font[CHIP8_FONT_SIZE] = {
    0xF0, 0x90, 0x90, 0x90, 0xF0, /* 0 */
    0x20, 0x60, 0x20, 0x20, 0x70, /* 1 */
    0xF0, 0x10, 0xF0, 0x80, 0xF0, /* 2 */
    0xF0, 0x10, 0xF0, 0x10, 0xF0, /* 3 */
    0x90, 0x90, 0xF0, 0x10, 0x10, /* 4 */
    0xF0, 0x80, 0xF0, 0x10, 0xF0, /* 5 */
    0xF0, 0x80, 0xF0, 0x90, 0xF0, /* 6 */
    0xF0, 0x10, 0x20, 0x40, 0x40, /* 7 */
    0xF0, 0x90, 0xF0, 0x90, 0xF0, /* 8 */
    0xF0, 0x90, 0xF0, 0x10, 0xF0, /* 9 */
    0xF0, 0x90, 0xF0, 0x90, 0x90, /* A */
    0xE0, 0x90, 0xE0, 0x90, 0xE0, /* B */
    0xF0, 0x80, 0x80, 0x80, 0xF0, /* C */
    0xE0, 0x90, 0x90, 0x90, 0xE0, /* D */
    0xF0, 0x80, 0xF0, 0x80, 0xF0, /* E */
    0xF0, 0x80, 0xF0, 0x80, 0x80, /* F */
};

/*
 * SUPER-CHIP big font: the 16 hexadecimal digits, 8x10 pixels each (10
 * bytes per digit, one byte per row). Loaded at 0x0A0, immediately after
 * the small font. FX30 and FX29 (with VX in 0x10-0x19) point here.
 */
static const uint8_t chip8_big_font[CHIP8_BIG_FONT_SIZE] = {
    0x3C, 0x7E, 0xE7, 0xC3, 0xC3, 0xC3, 0xC3, 0xE7, 0x7E, 0x3C, /* 0 */
    0x18, 0x38, 0x78, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x7E, /* 1 */
    0x3C, 0x7E, 0xE7, 0xC3, 0x06, 0x0C, 0x18, 0x30, 0x60, 0xFF, /* 2 */
    0x3C, 0x7E, 0xE7, 0x03, 0x0E, 0x0E, 0x03, 0xE7, 0x7E, 0x3C, /* 3 */
    0x06, 0x0E, 0x1E, 0x36, 0x66, 0xC6, 0xFF, 0x06, 0x06, 0x06, /* 4 */
    0xFF, 0xC0, 0xC0, 0xFC, 0xFE, 0x07, 0x03, 0xE7, 0x7E, 0x3C, /* 5 */
    0x3C, 0x7E, 0xE7, 0xC0, 0xFC, 0xFE, 0xE7, 0xE7, 0x7E, 0x3C, /* 6 */
    0xFF, 0xFF, 0x03, 0x06, 0x0C, 0x18, 0x30, 0x30, 0x30, 0x30, /* 7 */
    0x3C, 0x7E, 0xE7, 0xE7, 0x7E, 0x7E, 0xE7, 0xE7, 0x7E, 0x3C, /* 8 */
    0x3C, 0x7E, 0xE7, 0xE7, 0x7F, 0x3F, 0x03, 0xE7, 0x7E, 0x3C, /* 9 */
    0x3C, 0x7E, 0xE7, 0xE7, 0xFF, 0xFF, 0xE7, 0xE7, 0xE7, 0xE7, /* A */
    0xFC, 0xFE, 0xE7, 0xE7, 0xFE, 0xFE, 0xE7, 0xE7, 0xFE, 0xFC, /* B */
    0x3C, 0x7E, 0xE7, 0xE0, 0xE0, 0xE0, 0xE0, 0xE7, 0x7E, 0x3C, /* C */
    0xFC, 0xFE, 0xE7, 0xE7, 0xE7, 0xE7, 0xE7, 0xE7, 0xFE, 0xFC, /* D */
    0xFF, 0xFF, 0xE0, 0xE0, 0xFC, 0xFC, 0xE0, 0xE0, 0xFF, 0xFF, /* E */
    0xFF, 0xFF, 0xE0, 0xE0, 0xFC, 0xFC, 0xE0, 0xE0, 0xE0, 0xE0, /* F */
};

void chip8_init(Chip8 *chip8)
{
    memset(chip8, 0, sizeof(*chip8));

    memcpy(&chip8->memory[CHIP8_FONT_START], chip8_font, CHIP8_FONT_SIZE);
    memcpy(&chip8->memory[CHIP8_BIG_FONT_START], chip8_big_font, CHIP8_BIG_FONT_SIZE);

    chip8->pc = CHIP8_PROGRAM_START;
    chip8->plane_mask = 0x01; /* plane 1 selected, as plain CHIP-8 */
    chip8->audio_pitch = 64;  /* XO-CHIP default: 4000 Hz */

    /* Seed the instance's own PRNG for CXNN. Keeping the generator inside
     * the state (instead of global srand/rand) leaves no process-wide side
     * effects and keeps the core embeddable. */
    chip8->rng_state = (uint32_t)time(NULL) ^ 0x9E3779B9u;
    if (chip8->rng_state == 0) {
        chip8->rng_state = 0x12345678u;
    }

    /* Default behavior: original COSMAC VIP. */
    chip8->quirks.shift_copies_vy = true;
    chip8->quirks.memory_increments_i = true;
    chip8->quirks.logic_resets_vf = true;
    chip8->quirks.jump_uses_v0 = true;
    chip8->quirks.display_waits_for_vblank = true;
}

void chip8_enable_schip(Chip8 *chip8)
{
    chip8->schip = true;

    /* Modern SUPER-CHIP behavior, as implemented by SCHIP and Octo. The
     * CLI flags still override these afterwards. */
    chip8->quirks.shift_copies_vy = false;
    chip8->quirks.memory_increments_i = false;
    chip8->quirks.logic_resets_vf = false;
    chip8->quirks.jump_uses_v0 = false;
    chip8->quirks.display_waits_for_vblank = false;
}

void chip8_enable_xochip(Chip8 *chip8)
{
    chip8_enable_schip(chip8);
    chip8->xochip = true;
}

bool chip8_load_rom(Chip8 *chip8, const char *path)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        fprintf(stderr, "Could not open ROM '%s': %s\n", path, strerror(errno));
        return false;
    }

    if (fseek(file, 0, SEEK_END) != 0) {
        fprintf(stderr, "Could not read ROM '%s': %s\n", path, strerror(errno));
        fclose(file);
        return false;
    }

    long size = ftell(file);
    if (size < 0) {
        fprintf(stderr, "Could not measure ROM '%s': %s\n", path, strerror(errno));
        fclose(file);
        return false;
    }

    if (size == 0) {
        fprintf(stderr, "ROM '%s' is empty\n", path);
        fclose(file);
        return false;
    }

    const long limit = chip8->xochip ? CHIP8_MEMORY_SIZE : 4096;
    if (size > limit - CHIP8_PROGRAM_START) {
        fprintf(stderr,
                "ROM '%s' is too large: %ld bytes (max %ld bytes)\n",
                path, size, limit - CHIP8_PROGRAM_START);
        fclose(file);
        return false;
    }

    rewind(file);
    size_t read = fread(&chip8->memory[CHIP8_PROGRAM_START], 1, (size_t)size, file);
    fclose(file);

    if (read != (size_t)size) {
        fprintf(stderr, "Could not read ROM '%s': expected %ld bytes, got %zu\n",
                path, size, read);
        return false;
    }

    return true;
}

/*
 * Cycle-time errors are printed at most once per unique (pc, opcode)
 * pair. A broken ROM looping on a bad instruction would otherwise emit
 * thousands of identical lines per second (one write() syscall each,
 * which is enough to stall the frame loop). When the log is full, new
 * pairs are suppressed too, so stderr stays bounded for any input.
 */
static bool error_already_reported(Chip8 *chip8, uint16_t addr, uint16_t opcode)
{
    for (uint8_t k = 0; k < chip8->error_log_count; k++) {
        if (chip8->error_log_pc[k] == addr && chip8->error_log_opcode[k] == opcode) {
            return true;
        }
    }
    if (chip8->error_log_count >= CHIP8_ERROR_LOG_SIZE) {
        return true;
    }
    chip8->error_log_pc[chip8->error_log_count] = addr;
    chip8->error_log_opcode[chip8->error_log_count] = opcode;
    chip8->error_log_count = (uint8_t)(chip8->error_log_count + 1);
    return false;
}

/* Reports an undefined opcode once per (pc, opcode) (see above). */
static void report_unknown(Chip8 *chip8, uint16_t addr, uint16_t opcode)
{
    if (!error_already_reported(chip8, addr, opcode)) {
        fprintf(stderr, "Opcode not implemented: 0x%04X\n", opcode);
    }
}

/* Highest memory address the current mode may touch: plain CHIP-8 and
 * SCHIP stay inside the original 4 KB, XO-CHIP exposes all 64 KB. */
static unsigned int memory_limit(const Chip8 *chip8)
{
    return chip8->xochip ? CHIP8_MEMORY_SIZE : 4096u;
}

/* Clears the selected drawing planes only (XO-CHIP FN01); unselected planes
 * keep their pixels. */
static void clear_planes(Chip8 *chip8)
{
    const uint8_t keep = (uint8_t)~chip8->plane_mask;
    const int count = CHIP8_SCREEN_WIDTH * CHIP8_SCREEN_HEIGHT;
    for (int k = 0; k < count; k++) {
        chip8->display[k] &= keep;
    }
}

/* Scrolls the selected planes vertically by `pixels` rows; vacated rows are
 * cleared. Only the plane bits in plane_mask move. */
static void scroll_vertical(Chip8 *chip8, int pixels, bool down)
{
    const int width = CHIP8_SCREEN_WIDTH;
    const int height = CHIP8_SCREEN_HEIGHT;
    const uint8_t mask = chip8->plane_mask;
    const uint8_t keep = (uint8_t)~mask;

    if (mask == 0 || pixels <= 0) {
        return;
    }
    if (pixels >= height) {
        clear_planes(chip8);
        return;
    }
    if (down) {
        for (int y = height - 1; y >= pixels; y--) {
            for (int x = 0; x < width; x++) {
                uint8_t *dst = &chip8->display[y * width + x];
                uint8_t src = chip8->display[(y - pixels) * width + x];
                *dst = (uint8_t)((*dst & keep) | (src & mask));
            }
        }
        for (int y = 0; y < pixels; y++) {
            for (int x = 0; x < width; x++) {
                chip8->display[y * width + x] &= keep;
            }
        }
    } else {
        for (int y = 0; y + pixels < height; y++) {
            for (int x = 0; x < width; x++) {
                uint8_t *dst = &chip8->display[y * width + x];
                uint8_t src = chip8->display[(y + pixels) * width + x];
                *dst = (uint8_t)((*dst & keep) | (src & mask));
            }
        }
        for (int y = height - pixels; y < height; y++) {
            for (int x = 0; x < width; x++) {
                chip8->display[y * width + x] &= keep;
            }
        }
    }
}

/* Scrolls the selected planes down by `pixels` rows. */
static void scroll_down(Chip8 *chip8, int pixels)
{
    scroll_vertical(chip8, pixels, true);
}

/* Scrolls the selected planes up by `pixels` rows (XO-CHIP 00DN). */
static void scroll_up(Chip8 *chip8, int pixels)
{
    scroll_vertical(chip8, pixels, false);
}

/* Scrolls the selected planes horizontally: positive = right, negative = left.
 * Vacated columns are cleared; unselected planes do not move. */
static void scroll_horizontal(Chip8 *chip8, int pixels)
{
    const int width = CHIP8_SCREEN_WIDTH;
    const int height = CHIP8_SCREEN_HEIGHT;
    const uint8_t mask = chip8->plane_mask;
    const uint8_t keep = (uint8_t)~mask;
    int shift = pixels < 0 ? -pixels : pixels;

    if (mask == 0 || shift == 0) {
        return;
    }
    if (shift >= width) {
        clear_planes(chip8);
        return;
    }
    for (int row = 0; row < height; row++) {
        uint8_t *line = &chip8->display[row * width];
        if (pixels > 0) {
            for (int x = width - 1; x >= shift; x--) {
                line[x] = (uint8_t)((line[x] & keep) | (line[x - shift] & mask));
            }
            for (int x = 0; x < shift; x++) {
                line[x] &= keep;
            }
        } else {
            for (int x = 0; x + shift < width; x++) {
                line[x] = (uint8_t)((line[x] & keep) | (line[x + shift] & mask));
            }
            for (int x = width - shift; x < width; x++) {
                line[x] &= keep;
            }
        }
    }
}

/* XORs one 2x2 lores block on a single plane and tracks collisions. */
static void toggle_lores_block(Chip8 *chip8, int px, int py, uint8_t plane_bit,
                               bool *collision)
{
    for (int dy = 0; dy < 2; dy++) {
        for (int dx = 0; dx < 2; dx++) {
            uint8_t *pixel = &chip8->display[(py + dy) * CHIP8_SCREEN_WIDTH + px + dx];
            if ((*pixel & plane_bit) != 0) {
                *collision = true;
            }
            *pixel ^= plane_bit;
        }
    }
}

/* Draws the lores part of one plane: rows of 8 or 16 pixels (DXY0), each
 * logical pixel expanded to a 2x2 physical block. */
static void draw_lores_plane(Chip8 *chip8, int start_x, int start_y, int rows,
                             int bytes_per_row, uint8_t plane_bit,
                             unsigned int data_start, bool *collision)
{
    const int bits = bytes_per_row * 8;
    const int sx = (start_x % CHIP8_DISPLAY_WIDTH) * 2;
    const int sy = (start_y % CHIP8_DISPLAY_HEIGHT) * 2;

    for (int row = 0; row < rows; row++) {
        unsigned int address = data_start + (unsigned int)(row * bytes_per_row);
        if (address >= memory_limit(chip8)) {
            break;
        }
        unsigned int sprite = chip8->memory[address];
        if (bytes_per_row == 2) {
            unsigned int next = address + 1;
            sprite = (sprite << 8) |
                     (next < memory_limit(chip8) ? chip8->memory[next] : 0u);
        }

        int py = sy + row * 2;
        if (py >= CHIP8_SCREEN_HEIGHT) {
            break; /* sprite leaves through the bottom: clipped */
        }
        for (int bit = 0; bit < bits; bit++) {
            if ((sprite & (1u << (bits - 1 - bit))) == 0) {
                continue;
            }
            int px = sx + bit * 2;
            if (px >= CHIP8_SCREEN_WIDTH) {
                continue; /* sprite leaves through the right edge */
            }
            toggle_lores_block(chip8, px, py, plane_bit, collision);
        }
    }
}

/* Draws the hires part of one plane: 8 pixels wide, or 16x16 for DXY0.
 * Coordinates wrap, pixels clip at the edges, and collisions/clipped bottom
 * rows are counted per row (SCHIP 1.1 / XO-CHIP). */
static void draw_hires_plane(Chip8 *chip8, int start_x, int start_y, int rows,
                             int bytes_per_row, uint8_t plane_bit,
                             unsigned int data_start, bool count_clipped,
                             int *collisions)
{
    const int bits = bytes_per_row * 8;
    int sx = start_x % CHIP8_SCREEN_WIDTH;
    int sy = start_y % CHIP8_SCREEN_HEIGHT;

    for (int row = 0; row < rows; row++) {
        unsigned int address = data_start + (unsigned int)(row * bytes_per_row);
        if (address >= memory_limit(chip8)) {
            break;
        }
        unsigned int sprite = chip8->memory[address];
        if (bytes_per_row == 2) {
            unsigned int next = address + 1;
            sprite = (sprite << 8) |
                     (next < memory_limit(chip8) ? chip8->memory[next] : 0u);
        }

        int py = sy + row;
        bool hit = false;
        if (py >= CHIP8_SCREEN_HEIGHT) {
            /* SCHIP counts a row clipped by the bottom edge; XO-CHIP VF is
             * only set by an actual collision. */
            hit = count_clipped;
        } else {
            for (int bit = 0; bit < bits; bit++) {
                if ((sprite & (1u << (bits - 1 - bit))) == 0) {
                    continue;
                }
                int px = sx + bit;
                if (px >= CHIP8_SCREEN_WIDTH) {
                    continue;
                }
                uint8_t *pixel = &chip8->display[py * CHIP8_SCREEN_WIDTH + px];
                if ((*pixel & plane_bit) != 0) {
                    hit = true;
                }
                *pixel ^= plane_bit;
            }
        }
        if (hit) {
            (*collisions)++;
        }
    }
}

/* Draws a sprite on every selected plane. With both planes selected the
 * sprite data is stored plane by plane (plane 1 first), as XO-CHIP requires.
 * VF = 1 on any lores collision; in hires, VF = rows collided or clipped. */
static void draw_sprite(Chip8 *chip8, int start_x, int start_y, int rows,
                        int bytes_per_row, bool lores)
{
    const unsigned int plane_size = (unsigned int)(rows * bytes_per_row);
    unsigned int plane_index = 0;

    if (lores) {
        bool collision = false;
        for (int plane = 0; plane < 2; plane++) {
            if ((chip8->plane_mask & (1u << plane)) == 0) {
                continue;
            }
            draw_lores_plane(chip8, start_x, start_y, rows, bytes_per_row,
                             (uint8_t)(1u << plane),
                             (unsigned int)chip8->i + plane_index * plane_size,
                             &collision);
            plane_index++;
        }
        chip8->v[0xF] = collision ? 1 : 0;
    } else {
        int collisions = 0;
        for (int plane = 0; plane < 2; plane++) {
            if ((chip8->plane_mask & (1u << plane)) == 0) {
                continue;
            }
            draw_hires_plane(chip8, start_x, start_y, rows, bytes_per_row,
                             (uint8_t)(1u << plane),
                             (unsigned int)chip8->i + plane_index * plane_size,
                             !chip8->xochip, &collisions);
            plane_index++;
        }
        /* XO-CHIP defines VF as a collision flag (set if either plane lost a
         * pixel); plain SCHIP keeps the per-row count (SCHIP 1.1). */
        chip8->v[0xF] = chip8->xochip ? (collisions > 0 ? 1 : 0)
                                      : (uint8_t)collisions;
    }
}

/* PC arithmetic: plain CHIP-8/SCHIP wrap at 12 bits; XO-CHIP keeps the full
 * 16-bit range (its program counter is 16 bits wide). */
static uint16_t wrap_pc(const Chip8 *chip8, uint16_t address)
{
    return chip8->xochip ? address : (uint16_t)(address & 0x0FFF);
}

static uint16_t advance_pc(const Chip8 *chip8, uint16_t address, unsigned int bytes)
{
    return wrap_pc(chip8, (uint16_t)(address + bytes));
}

/* The PC after a conditional skip: XO-CHIP skips the whole double-wide
 * F000 NNNN instruction (4 bytes), everything else skips 2 bytes. */
static uint16_t skip_target(const Chip8 *chip8)
{
    unsigned int bytes = 2;
    if (chip8->xochip && chip8->memory[chip8->pc] == 0xF0 &&
        chip8->memory[(uint16_t)(chip8->pc + 1)] == 0x00) {
        bytes = 4;
    }
    return advance_pc(chip8, chip8->pc, bytes);
}

/* Rewinds onto the current instruction (DXYN vblank park, FX0A wait). */
static uint16_t rewind_pc(const Chip8 *chip8)
{
    return wrap_pc(chip8, (uint16_t)(chip8->pc - 2));
}

void chip8_cycle(Chip8 *chip8)
{
    /* Fetch: instructions are 2 bytes, big-endian. Addresses wrap at 12 bits
     * on the real machine; XO-CHIP programs may run past 0x0FFF. */
    uint16_t pc = wrap_pc(chip8, chip8->pc);
    uint16_t opcode = (uint16_t)((chip8->memory[pc] << 8) |
                                 chip8->memory[(uint16_t)(pc + 1)]);
    chip8->pc = advance_pc(chip8, pc, 2);

    /* Decode: the usual fields of an XYN/NN/NNN instruction. */
    uint16_t nnn = (uint16_t)(opcode & 0x0FFF);       /* address: 12 bits */
    uint8_t nn = (uint8_t)(opcode & 0x00FF);          /* low byte: 8 bits */
    uint8_t n = (uint8_t)(opcode & 0x000F);           /* low nibble: 4 bits */
    uint8_t x = (uint8_t)((opcode >> 8) & 0x000F);    /* nibble of register VX */
    uint8_t y = (uint8_t)((opcode >> 4) & 0x000F);    /* nibble of register VY */

    switch ((opcode >> 12) & 0x000F) {
    case 0x0:
        if (opcode == 0x00E0) {
            /* 00E0 - CLS: clear the selected drawing planes (plain CHIP-8 only
             * has plane 1). No VF effect. */
            clear_planes(chip8);
        } else if (opcode == 0x00EE) {
            /* 00EE - RET: return from subroutine. Pops the stack and jumps
             * to the saved address (the instruction after the CALL).
             * No VF effect. On underflow, the error is reported and the
             * instruction is skipped. */
            if (chip8->sp == 0) {
                if (!error_already_reported(chip8, pc, opcode)) {
                    fprintf(stderr, "Stack underflow: 00EE executed with no active subroutines\n");
                }
            } else {
                chip8->sp--;
                chip8->pc = chip8->stack[chip8->sp];
            }
        } else if (chip8->xochip && (opcode & 0xFFF0) == 0x00D0 && n > 0) {
            /* 00DN - SCU nibble (XO-CHIP): scroll the selected planes up N
             * logical rows (2N physical in lores, mirroring 00CN). */
            scroll_up(chip8, n * (chip8->hires ? 1 : 2));
        } else if (chip8->schip && opcode == 0x00FB) {
            /* 00FB - SCR: scroll right 4 pixels. Lores uses 4 logical
             * pixels (8 physical), matching modern SCHIP/Octo. No VF effect. */
            scroll_horizontal(chip8, chip8->hires ? 4 : 8);
        } else if (chip8->schip && opcode == 0x00FC) {
            /* 00FC - SCL: scroll left 4 pixels (same lores scaling as 00FB). */
            scroll_horizontal(chip8, -(chip8->hires ? 4 : 8));
        } else if (chip8->schip && (opcode & 0xFFF0) == 0x00C0 && n > 0) {
            /* 00CN - SCD nibble: scroll down N pixels. Lores scrolls N
             * logical rows (2N physical); the legacy HP48 N/2 behavior is
             * not supported. No VF effect. */
            scroll_down(chip8, n * (chip8->hires ? 1 : 2));
        } else if (chip8->schip && opcode == 0x00FD) {
            /* 00FD - EXIT: ask the host to quit. No VF effect. */
            chip8->exit_requested = true;
        } else if (chip8->schip && opcode == 0x00FE) {
            /* 00FE - LOW: switch to 64x32 lores. SCHIP preserves the
             * framebuffer; XO-CHIP clears the screen. */
            chip8->hires = false;
            if (chip8->xochip) {
                memset(chip8->display, 0, sizeof(chip8->display));
            }
        } else if (chip8->schip && opcode == 0x00FF) {
            /* 00FF - HIGH: switch to 128x64 hires. SCHIP preserves the
             * framebuffer; XO-CHIP clears the screen. */
            chip8->hires = true;
            if (chip8->xochip) {
                memset(chip8->display, 0, sizeof(chip8->display));
            }
        } else {
            /* 0NNN - SYS addr: ignored on CHIP-8 (historical RCA 1802 call).
             * Treated as a silent no-op per spec. */
        }
        break;

    case 0x1:
        /* 1NNN - JP addr: PC = NNN. No VF effect. */
        chip8->pc = nnn;
        break;

    case 0x2:
        /* 2NNN - CALL addr: push the return address (already past this
         * instruction) on the stack and jump to NNN. No VF effect.
         * On overflow, the error is reported and the call is skipped. */
        if (chip8->sp >= CHIP8_STACK_DEPTH) {
            if (!error_already_reported(chip8, pc, opcode)) {
                fprintf(stderr, "Stack overflow: CALL 0x%03X with %d active subroutines\n",
                        nnn, CHIP8_STACK_DEPTH);
            }
        } else {
            chip8->stack[chip8->sp] = chip8->pc;
            chip8->sp = (uint8_t)(chip8->sp + 1);
            chip8->pc = nnn;
        }
        break;

    case 0x3:
        /* 3XNN - SE Vx, byte: skip the next instruction if VX == NN.
         * No VF effect. */
        if (chip8->v[x] == nn) {
            chip8->pc = skip_target(chip8);
        }
        break;

    case 0x4:
        /* 4XNN - SNE Vx, byte: skip the next instruction if VX != NN.
         * No VF effect. */
        if (chip8->v[x] != nn) {
            chip8->pc = skip_target(chip8);
        }
        break;

    case 0x5:
        /* 5XY0 - SE Vx, Vy: skip the next instruction if VX == VY.
         * No VF effect. N must be 0; 5XYN is not a defined opcode.
         * XO-CHIP reuses 5XY2/5XY3 for ranged register saves and loads. */
        if (chip8->xochip && (n == 2 || n == 3)) {
            /* 5XY2 - SAVE Vx-Vy / 5XY3 - LOAD Vx-Vy: copy the inclusive
             * range between VX and VY in the order the arguments are given
             * (so the range may be ascending or descending). I is not
             * incremented; bytes outside memory are skipped. */
            int from = x;
            int to = y;
            int step = (from <= to) ? 1 : -1;
            unsigned int offset = 0;
            for (int k = from;; k += step) {
                unsigned int address = (unsigned int)chip8->i + offset;
                if (address < memory_limit(chip8)) {
                    if (n == 2) {
                        chip8->memory[address] = chip8->v[k];
                    } else {
                        chip8->v[k] = chip8->memory[address];
                    }
                }
                offset++;
                if (k == to) {
                    break;
                }
            }
            break;
        }
        if (n != 0) {
            report_unknown(chip8, pc, opcode);
            break;
        }
        if (chip8->v[x] == chip8->v[y]) {
            chip8->pc = skip_target(chip8);
        }
        break;

    case 0x6:
        /* 6XNN - LD Vx, byte: VX = NN. No VF effect. */
        chip8->v[x] = nn;
        break;

    case 0x7:
        /* 7XNN - ADD Vx, byte: VX = VX + NN (no carry, VF is not touched). */
        chip8->v[x] = (uint8_t)(chip8->v[x] + nn);
        break;

    case 0x8: {
        /* Arithmetic and logic group: the operands are read into locals
         * first, because VF may be one of them (X or Y can be F) and the
         * flag is always written last. */
        uint8_t vx = chip8->v[x];
        uint8_t vy = chip8->v[y];

        switch (n) {
        case 0x0:
            /* 8XY0 - LD Vx, Vy: VX = VY. No VF effect. */
            chip8->v[x] = vy;
            break;

        case 0x1:
            /* 8XY1 - OR Vx, Vy: VX = VX | VY. Quirk logic_resets_vf:
             * the original COSMAC VIP resets VF to 0 afterwards. */
            chip8->v[x] = (uint8_t)(vx | vy);
            if (chip8->quirks.logic_resets_vf) {
                chip8->v[0xF] = 0;
            }
            break;

        case 0x2:
            /* 8XY2 - AND Vx, Vy: VX = VX & VY. Quirk logic_resets_vf:
             * the original COSMAC VIP resets VF to 0 afterwards. */
            chip8->v[x] = (uint8_t)(vx & vy);
            if (chip8->quirks.logic_resets_vf) {
                chip8->v[0xF] = 0;
            }
            break;

        case 0x3:
            /* 8XY3 - XOR Vx, Vy: VX = VX ^ VY. Quirk logic_resets_vf:
             * the original COSMAC VIP resets VF to 0 afterwards. */
            chip8->v[x] = (uint8_t)(vx ^ vy);
            if (chip8->quirks.logic_resets_vf) {
                chip8->v[0xF] = 0;
            }
            break;

        case 0x4: {
            /* 8XY4 - ADD Vx, Vy: VX = VX + VY. VF = 1 on carry (result
             * > 255), 0 otherwise. The flag is computed from the original
             * operands and written after VX (if X == F, the flag wins). */
            unsigned int sum = (unsigned int)vx + vy;
            chip8->v[x] = (uint8_t)sum;
            chip8->v[0xF] = (sum > 0xFF) ? 1 : 0;
            break;
        }

        case 0x5: {
            /* 8XY5 - SUB Vx, Vy: VX = VX - VY. VF = 1 when there is no
             * borrow (VX >= VY), 0 otherwise. Flag written after VX. */
            bool no_borrow = vx >= vy;
            chip8->v[x] = (uint8_t)(vx - vy);
            chip8->v[0xF] = no_borrow ? 1 : 0;
            break;
        }

        case 0x6: {
            /* 8XY6 - SHR Vx: shift right by 1. Quirk shift_copies_vy:
             * VY is copied into VX first (COSMAC VIP); otherwise VX is
             * shifted in place (SCHIP). VF = the bit shifted out, written
             * after VX (if X == F, the flag wins). */
            uint8_t src = chip8->quirks.shift_copies_vy ? vy : vx;
            chip8->v[x] = (uint8_t)(src >> 1);
            chip8->v[0xF] = (uint8_t)(src & 0x01);
            break;
        }

        case 0x7: {
            /* 8XY7 - SUBN Vx, Vy: VX = VY - VX. VF = 1 when there is no
             * borrow (VY >= VX), 0 otherwise. Flag written after VX. */
            bool no_borrow = vy >= vx;
            chip8->v[x] = (uint8_t)(vy - vx);
            chip8->v[0xF] = no_borrow ? 1 : 0;
            break;
        }

        case 0xE: {
            /* 8XYE - SHL Vx: shift left by 1. Quirk shift_copies_vy:
             * VY is copied into VX first (COSMAC VIP); otherwise VX is
             * shifted in place (SCHIP). VF = the bit shifted out, written
             * after VX (if X == F, the flag wins). */
            uint8_t src = chip8->quirks.shift_copies_vy ? vy : vx;
            chip8->v[x] = (uint8_t)(src << 1);
            chip8->v[0xF] = (uint8_t)((src >> 7) & 0x01);
            break;
        }

        default:
            report_unknown(chip8, pc, opcode);
            break;
        }
        break;
    }

    case 0x9:
        /* 9XY0 - SNE Vx, Vy: skip the next instruction if VX != VY.
         * No VF effect. N must be 0; 9XYN is not a defined opcode. */
        if (n != 0) {
            report_unknown(chip8, pc, opcode);
            break;
        }
        if (chip8->v[x] != chip8->v[y]) {
            chip8->pc = skip_target(chip8);
        }
        break;

    case 0xA:
        /* ANNN - LD I, addr: I = NNN. No VF effect. */
        chip8->i = nnn;
        break;

    case 0xB:
        /* BNNN - JP V0, addr: jump to NNN + V0 (quirk jump_uses_v0, the
         * COSMAC VIP behavior). With the quirk disabled (SCHIP), the
         * offset is VX instead, where X is the middle nibble of the
         * opcode. No VF effect. */
        if (chip8->quirks.jump_uses_v0) {
            chip8->pc = (uint16_t)((nnn + chip8->v[0]) & 0x0FFF);
        } else {
            chip8->pc = (uint16_t)((nnn + chip8->v[x]) & 0x0FFF);
        }
        break;

    case 0xC: {
        /* CXNN - RND Vx, byte: VX = (random byte) & NN. The mask limits
         * the result to NN's bits. Randomness comes from the instance's
         * xorshift32 generator. No VF effect. */
        chip8->rng_state ^= chip8->rng_state << 13;
        chip8->rng_state ^= chip8->rng_state >> 17;
        chip8->rng_state ^= chip8->rng_state << 5;
        chip8->v[x] = (uint8_t)(chip8->rng_state & nn);
        break;
    }

    case 0xD:
        /* DXYN - DRW Vx, Vy, nibble: draw an N-byte sprite at (VX, VY).
         * The starting coordinates wrap; pixels leaving the screen are
         * clipped. It is an XOR draw: a pixel that was on turns off.
         * Lores (64x32): each logical pixel is a 2x2 physical block and
         * VF = 1 if any pixel was turned off, 0 otherwise.
         * Hires (SUPER-CHIP, 128x64): 8-pixel-wide rows (two bytes per row
         * for DXY0's 16x16 sprite) and VF = number of rows that collided or
         * were clipped at the bottom.
         * DXY0 is a 16x16 sprite only in hires; it is a no-op in lores.
         * VF is written last, in case X or Y is F (the flag must not
         * interfere with the drawing).
         * Quirk display_waits_for_vblank (COSMAC VIP): after drawing, the
         * CPU is blocked on this same instruction until the host signals
         * the end of the frame with chip8_frame_end(), so every sprite
         * costs one frame. */
        if (chip8->waiting_for_frame) {
            /* Already drawn: stay parked on this instruction. */
            chip8->pc = rewind_pc(chip8);
            break;
        }
        if (chip8->xochip) {
            /* XO-CHIP: DXY0 is 16x16 in both modes; both selected planes are
             * drawn, plane 1 data first. */
            int rows = (n == 0) ? 16 : n;
            int bytes_per_row = (n == 0) ? 2 : 1;
            draw_sprite(chip8, chip8->v[x], chip8->v[y], rows, bytes_per_row,
                        !chip8->hires);
        } else if (chip8->schip && !chip8->hires && n == 0) {
            /* SCHIP DXY0 only means 16x16 in hires mode: no-op in lores. */
            break;
        } else if (chip8->schip && chip8->hires) {
            int rows = (n == 0) ? 16 : n;
            int bytes_per_row = (n == 0) ? 2 : 1;
            draw_sprite(chip8, chip8->v[x], chip8->v[y], rows, bytes_per_row,
                        false);
        } else {
            draw_sprite(chip8, chip8->v[x], chip8->v[y], n, 1, true);
        }

        if (chip8->quirks.display_waits_for_vblank) {
            chip8->waiting_for_frame = true;
            chip8->pc = rewind_pc(chip8);
        }
        break;

    case 0xE:
        /* EX9E/EXA1 - key skips: skip the next instruction depending on
         * whether the key numbered by VX is currently pressed. VX is
         * masked to the 16-key keypad. No VF effect. */
        switch (nn) {
        case 0x9E:
            /* EX9E - SKP Vx: skip if the key is pressed. */
            if (chip8->keys[chip8->v[x] & 0x0F]) {
                chip8->pc = skip_target(chip8);
            }
            break;

        case 0xA1:
            /* EXA1 - SKNP Vx: skip if the key is not pressed. */
            if (!chip8->keys[chip8->v[x] & 0x0F]) {
                chip8->pc = skip_target(chip8);
            }
            break;

        default:
            report_unknown(chip8, pc, opcode);
            break;
        }
        break;

    case 0xF:
        if (opcode == 0xF000) {
            /* F000 NNNN - LD I, long addr (XO-CHIP): the operand is a
             * 16-bit address in the two bytes after the instruction. */
            if (!chip8->xochip) {
                report_unknown(chip8, pc, opcode);
                break;
            }
            uint16_t at = chip8->pc; /* points at the operand */
            uint16_t value = (uint16_t)((chip8->memory[at] << 8) |
                                        chip8->memory[(uint16_t)(at + 1)]);
            chip8->i = value;
            chip8->pc = advance_pc(chip8, chip8->pc, 2);
            break;
        }
        switch (nn) {
        case 0x01:
            /* FN01 - PLANE n (XO-CHIP): select drawing planes by bitmask
             * (0 = none, 1 = plane 1, 2 = plane 2, 3 = both). N is the
             * middle nibble of the opcode, not a register. */
            if (!chip8->xochip || x > 3) {
                report_unknown(chip8, pc, opcode);
            } else {
                chip8->plane_mask = x;
            }
            break;

        case 0x02:
            /* F002 - AUDIO (XO-CHIP): copy 16 bytes starting at I into the
             * pattern buffer played by the sound buzzer. Later writes to
             * memory do not change the buffer until F002 runs again. */
            if (!chip8->xochip) {
                report_unknown(chip8, pc, opcode);
                break;
            }
            for (int k = 0; k < 16; k++) {
                unsigned int address = (unsigned int)chip8->i + (unsigned int)k;
                chip8->audio_pattern[k] =
                    address < memory_limit(chip8) ? chip8->memory[address] : 0;
            }
            break;
        case 0x0A:
            /* FX0A - LD Vx, k: wait for a key press and then for its
             * release, and only then VX = key. The PC stays on this
             * instruction while waiting (the CPU is effectively halted);
             * the delay and sound timers keep ticking. The first key that
             * goes down is latched and must be the one released. */
            if (!chip8->waiting_for_key) {
                chip8->waiting_for_key = true;
                chip8->waiting_key = -1;
            }
            if (chip8->waiting_key < 0) {
                for (int k = 0; k < CHIP8_KEY_COUNT; k++) {
                    if (chip8->keys[k]) {
                        chip8->waiting_key = k;
                        break;
                    }
                }
            }
            if (chip8->waiting_key >= 0 && !chip8->keys[chip8->waiting_key]) {
                chip8->v[x] = (uint8_t)chip8->waiting_key;
                chip8->waiting_for_key = false;
            } else {
                chip8->pc = rewind_pc(chip8);
            }
            break;

        case 0x07:
            /* FX07 - LD Vx, delay: VX = the delay timer. No VF effect. */
            chip8->v[x] = chip8->delay_timer;
            break;

        case 0x15:
            /* FX15 - LD delay, Vx: the delay timer = VX. No VF effect. */
            chip8->delay_timer = chip8->v[x];
            break;

        case 0x18:
            /* FX18 - LD sound, Vx: the sound timer = VX (the speaker
             * beeps while it counts down). No VF effect. */
            chip8->sound_timer = chip8->v[x];
            break;

        case 0x1E:
            /* FX1E - ADD I, Vx: I = I + VX. No VF effect (the COSMAC VIP
             * does not set the overflow flag here, and no quirk applies). */
            chip8->i = (uint16_t)(chip8->i + chip8->v[x]);
            break;

        case 0x29:
            /* FX29 - LD F, Vx: I = the address of the font sprite for the
             * hex digit in VX. Normally the 5-byte small font at 0x050;
             * with SCHIP, VX = 0x10-0x19 selects the 10-byte big font
             * digit. No VF effect. */
            if (chip8->schip && (chip8->v[x] & 0xF0) == 0x10 &&
                (chip8->v[x] & 0x0F) <= 9) {
                chip8->i = (uint16_t)(CHIP8_BIG_FONT_START +
                                      (chip8->v[x] & 0x0F) * 10);
            } else {
                chip8->i = (uint16_t)(CHIP8_FONT_START + (chip8->v[x] & 0x0F) * 5);
            }
            break;

        case 0x30:
            /* FX30 - LD HF, Vx (SCHIP): I = the address of the 10-byte big
             * font digit in VX. No VF effect. Undefined without SCHIP. */
            if (chip8->schip) {
                chip8->i = (uint16_t)(CHIP8_BIG_FONT_START +
                                      (chip8->v[x] & 0x0F) * 10);
            } else {
                report_unknown(chip8, pc, opcode);
            }
            break;

        case 0x3A:
            /* FX3A - PITCH := Vx (XO-CHIP): playback rate of the audio
             * pattern, 4000*2^((VX-64)/48) Hz. No VF effect. */
            if (chip8->xochip) {
                chip8->audio_pitch = chip8->v[x];
            } else {
                report_unknown(chip8, pc, opcode);
            }
            break;

        case 0x33:
            /* FX33 - LD B, Vx: store the binary-coded decimal of VX at
             * I, I+1 (hundreds/tens) and I+2 (ones). I is unchanged.
             * No VF effect. Bytes outside memory are skipped. */
            {
                uint8_t value = chip8->v[x];
                uint8_t digits[3] = {
                    (uint8_t)(value / 100),
                    (uint8_t)((value / 10) % 10),
                    (uint8_t)(value % 10),
                };
                for (int k = 0; k < 3; k++) {
                    unsigned int address = (unsigned int)chip8->i + (unsigned int)k;
                    if (address < memory_limit(chip8)) {
                        chip8->memory[address] = digits[k];
                    }
                }
            }
            break;

        case 0x55:
            /* FX55 - LD [I], Vx: store V0..VX starting at I. Quirk
             * memory_increments_i: afterwards I = I + X + 1 (COSMAC VIP);
             * otherwise I is left unchanged. No VF effect. */
            for (int k = 0; k <= x; k++) {
                unsigned int address = (unsigned int)chip8->i + (unsigned int)k;
                if (address < memory_limit(chip8)) {
                    chip8->memory[address] = chip8->v[k];
                }
            }
            if (chip8->quirks.memory_increments_i) {
                chip8->i = (uint16_t)(chip8->i + x + 1);
            }
            break;

        case 0x65:
            /* FX65 - LD Vx, [I]: load V0..VX from I. Quirk
             * memory_increments_i: afterwards I = I + X + 1 (COSMAC VIP);
             * otherwise I is left unchanged. No VF effect. */
            for (int k = 0; k <= x; k++) {
                unsigned int address = (unsigned int)chip8->i + (unsigned int)k;
                if (address < memory_limit(chip8)) {
                    chip8->v[k] = chip8->memory[address];
                }
            }
            if (chip8->quirks.memory_increments_i) {
                chip8->i = (uint16_t)(chip8->i + x + 1);
            }
            break;

        case 0x75:
            /* FX75 - LD R, Vx: store V0..VX into the RPL flag registers.
             * SCHIP has 8 flags (X is clamped to 7); XO-CHIP exposes all 16.
             * No VF effect. Undefined without SCHIP. */
            if (chip8->schip) {
                int last = chip8->xochip ? x : ((x < 7) ? x : 7);
                for (int k = 0; k <= last; k++) {
                    chip8->flags[k] = chip8->v[k];
                }
            } else {
                report_unknown(chip8, pc, opcode);
            }
            break;

        case 0x85:
            /* FX85 - LD Vx, R: load V0..VX from the RPL flag registers.
             * SCHIP clamps X to 7; XO-CHIP exposes all 16. No VF effect.
             * Undefined without SCHIP. */
            if (chip8->schip) {
                int last = chip8->xochip ? x : ((x < 7) ? x : 7);
                for (int k = 0; k <= last; k++) {
                    chip8->v[k] = chip8->flags[k];
                }
            } else {
                report_unknown(chip8, pc, opcode);
            }
            break;

        default:
            report_unknown(chip8, pc, opcode);
            break;
        }
        break;
    }
}

void chip8_tick_timers(Chip8 *chip8)
{
    if (chip8->delay_timer > 0) {
        chip8->delay_timer--;
    }
    if (chip8->sound_timer > 0) {
        chip8->sound_timer--;
    }
}

void chip8_frame_end(Chip8 *chip8)
{
    if (chip8->waiting_for_frame) {
        chip8->waiting_for_frame = false;
        /* The CPU is parked on the DXYN that is waiting: step past it. */
        chip8->pc = advance_pc(chip8, chip8->pc, 2);
    }
}
