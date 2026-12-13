/* Tests for the XO-CHIP extensions: 16-bit I and PC, 64 KB data memory,
 * ranged register save/load, long address loads with double-wide skips,
 * two drawing planes with per-plane clear/scroll, 16x16 DXY0 in both modes,
 * plane masks, RPL flags up to VF, scroll-up and the audio pattern buffer.
 * With --xo / chip8_enable_xochip off, all of it must remain unavailable.
 *
 * Takes no arguments. Exit status 0 = all checks passed. */
#include <stdio.h>
#include <string.h>

#include "chip8.h"

static int failures = 0;

static void check(bool ok, const char *name)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", name);
    if (!ok) {
        failures++;
    }
}

static void prepare(Chip8 *c, bool xochip)
{
    chip8_init(c);
    if (xochip) {
        chip8_enable_xochip(c);
    }
    c->quirks.display_waits_for_vblank = false;
    c->pc = CHIP8_PROGRAM_START;
}

/* Writes a 2-byte opcode at the current PC and executes it. */
static void run(Chip8 *c, uint16_t opcode)
{
    c->memory[c->pc] = (uint8_t)(opcode >> 8);
    c->memory[(uint16_t)(c->pc + 1)] = (uint8_t)(opcode & 0xFF);
    chip8_cycle(c);
}

/* Writes a double-wide F000 NNNN instruction at the current PC. */
static void run_long(Chip8 *c, uint16_t opcode, uint16_t operand)
{
    c->memory[c->pc] = (uint8_t)(opcode >> 8);
    c->memory[(uint16_t)(c->pc + 1)] = (uint8_t)(opcode & 0xFF);
    c->memory[(uint16_t)(c->pc + 2)] = (uint8_t)(operand >> 8);
    c->memory[(uint16_t)(c->pc + 3)] = (uint8_t)(operand & 0xFF);
    chip8_cycle(c);
}

static int pixel(const Chip8 *c, int x, int y)
{
    return c->display[y * CHIP8_SCREEN_WIDTH + x];
}

int main(void)
{
    Chip8 c;

    /* ---- F000: 16-bit I, and conditional skips step over both words ---- */
    prepare(&c, true);
    run_long(&c, 0xF000, 0x1234);
    check(c.i == 0x1234 && c.pc == 0x0204,
          "F000 loads a 16-bit address into I and advances 4 bytes");

    prepare(&c, true);
    c.v[0] = 0x00;
    c.memory[0x200] = 0x30; /* 3XNN V0, 0x00: taken */
    c.memory[0x201] = 0x00;
    c.memory[0x202] = 0xF0; /* skipped F000 NNNN */
    c.memory[0x203] = 0x00;
    c.memory[0x204] = 0xAB;
    c.memory[0x205] = 0xCD;
    chip8_cycle(&c);
    check(c.pc == 0x0206 && c.i == 0,
          "a taken skip steps over the whole F000 NNNN instruction");

    prepare(&c, true);
    c.pc = 0x1000;
    c.memory[0x1000] = 0x60;
    c.memory[0x1001] = 0xAB;
    chip8_cycle(&c);
    check(c.pc == 0x1002 && c.v[0] == 0xAB,
          "XO-CHIP keeps a 16-bit program counter");

    /* ---- 64 KB of data memory through I ---- */
    prepare(&c, true);
    c.memory[0x2000] = 0x42;
    run_long(&c, 0xF000, 0x2000);
    c.v[0] = 0;
    run(&c, 0xF065); /* FX65: V0 = [I] */
    check(c.v[0] == 0x42, "I can read data above the original 4 KB");

    /* ---- 5XY2 / 5XY3: ranged register copy, order preserved ---- */
    prepare(&c, true);
    for (int k = 0; k < 16; k++) {
        c.v[k] = (uint8_t)(0x10 + k);
    }
    c.i = 0x0300;
    run(&c, 0x5122); /* save v1-v2 */
    check(c.memory[0x300] == 0x11 && c.memory[0x301] == 0x12 &&
              c.i == 0x0300,
          "5XY2 saves VX..VY in ascending order without touching I");

    c.i = 0x0310;
    run(&c, 0x5422); /* save v4-v2: descending */
    check(c.memory[0x310] == 0x14 && c.memory[0x311] == 0x13 &&
              c.memory[0x312] == 0x12,
          "5XY2 follows a descending register range");

    c.memory[0x320] = 0xAA;
    c.memory[0x321] = 0xBB;
    c.i = 0x0320;
    run(&c, 0x5323); /* load v3-v2: descending */
    check(c.v[3] == 0xAA && c.v[2] == 0xBB && c.i == 0x0320,
          "5XY3 loads a descending range without touching I");

    /* ---- Two drawing planes ---- */
    prepare(&c, true);
    c.v[0] = 0;
    c.v[1] = 0;
    c.i = 0x0400;
    c.memory[0x400] = 0x80;
    run(&c, 0xF201); /* plane 2 */
    run(&c, 0xD011); /* draw 1 row: 0x80 at (0,0) */
    check(c.plane_mask == 2 && pixel(&c, 0, 0) == 2 && pixel(&c, 2, 0) == 0,
          "FN01 selects plane 2 and DXYN draws only on it");
    run(&c, 0xD011);
    check(pixel(&c, 0, 0) == 0 && c.v[0xF] == 1,
          "drawing over a plane-2 pixel clears it and sets VF");

    prepare(&c, true);
    c.v[0] = 0;
    c.v[1] = 0;
    c.i = 0x0500;
    c.memory[0x500] = 0x80; /* plane 1 data */
    c.memory[0x501] = 0x00; /* plane 2 data */
    run(&c, 0xF301);        /* both planes */
    run(&c, 0xD011);
    check(pixel(&c, 0, 0) == 1 && pixel(&c, 2, 0) == 0,
          "with both planes selected the sprite data is plane 1 then plane 2");

    prepare(&c, true);
    c.v[0] = 0;
    c.v[1] = 0;
    c.i = 0x0600;
    c.memory[0x600] = 0xFF;
    run(&c, 0xF001); /* plane 0 */
    run(&c, 0xD011);
    check(pixel(&c, 0, 0) == 0 && c.v[0xF] == 0,
          "plane 0 draws nothing and leaves VF clear");

    /* ---- clear and scroll honour the plane mask ---- */
    prepare(&c, true);
    c.display[0] = 3;   /* both planes on (0,0) */
    c.display[130] = 1; /* plane 1 at (2,1) */
    run(&c, 0xF101);    /* plane 1 only */
    run(&c, 0x00E0);
    check(pixel(&c, 0, 0) == 2 && pixel(&c, 2, 1) == 0,
          "00E0 clears only the selected plane");

    prepare(&c, true);
    c.hires = true;
    c.display[0] = 1;  /* plane 1 at (0,0) */
    c.display[10] = 2; /* plane 2 at (10,0) */
    run(&c, 0xF101);
    run(&c, 0x00FB); /* scroll selected planes right 4 */
    check(pixel(&c, 4, 0) == 1 && pixel(&c, 0, 0) == 0 &&
              pixel(&c, 10, 0) == 2,
          "00FB scrolls only the selected plane");

    prepare(&c, true);
    c.hires = true;
    c.display[5 * CHIP8_SCREEN_WIDTH] = 1;
    run(&c, 0x00D3); /* scroll up 3 */
    check(pixel(&c, 0, 2) == 1 && pixel(&c, 0, 5) == 0,
          "00D3 scrolls up by N pixels");

    /* ---- DXY0 is 16x16 even in lores (Octo XO-CHIP behaviour) ---- */
    prepare(&c, true);
    c.v[0] = 0;
    c.v[1] = 0;
    c.i = 0x0700;
    for (int row = 0; row < 16; row++) {
        c.memory[0x700 + row * 2] = 0x80; /* leftmost pixel of each row */
        c.memory[0x701 + row * 2] = 0x00;
    }
    c.hires = false;
    run(&c, 0xD110);
    check(pixel(&c, 0, 0) == 1 && pixel(&c, 1, 0) == 1 &&
              pixel(&c, 1, 1) == 1 && pixel(&c, 0, 2) == 1 &&
              pixel(&c, 0, 30) == 1 && pixel(&c, 0, 31) == 1,
          "DXY0 draws a 16x16 lores sprite as 2x2 blocks");

    /* In XO-CHIP VF is a pure collision flag: clipping alone does not set
     * it, and any collision sets it to 1 (no row count). */
    prepare(&c, true);
    c.hires = true;
    c.v[0] = 0;
    c.v[1] = 60;
    c.i = 0x0900;
    for (int k = 0; k < 32; k++) {
        c.memory[0x900 + k] = 0xFF;
    }
    run(&c, 0xD110);
    check(c.v[0xF] == 0, "XO-CHIP clipping alone does not set VF");
    c.v[1] = 0;
    run(&c, 0xD110);
    run(&c, 0xD110);
    check(c.v[0xF] == 1, "XO-CHIP collision sets VF to 1, not a row count");

    /* Hires drawing with both planes: plane 1 data then plane 2 data. */
    prepare(&c, true);
    c.hires = true;
    c.v[0] = 0;
    c.v[1] = 0;
    c.i = 0x0A00;
    c.memory[0xA00] = 0x80; /* plane 1: pixel 0 */
    c.memory[0xA01] = 0x01; /* plane 2: pixel 7 */
    run(&c, 0xF301);
    run(&c, 0xD011);
    check(pixel(&c, 0, 0) == 1 && pixel(&c, 7, 0) == 2 && c.v[0xF] == 0,
          "hires sprites consume plane 1 data before plane 2 data");

    /* DXY0 with both planes: 32 bytes per plane. */
    prepare(&c, true);
    c.hires = true;
    c.v[0] = 0;
    c.v[1] = 0;
    c.i = 0x0B00;
    c.memory[0xB00] = 0x80;  /* plane 1, first row */
    c.memory[0xB20] = 0x01;  /* plane 2, first row */
    run(&c, 0xF301);
    run(&c, 0xD110);
    check(pixel(&c, 0, 0) == 1 && pixel(&c, 7, 0) == 2,
          "DXY0 with both planes advances 32 bytes per plane");

    /* ---- RPL flags go up to VF in XO-CHIP ---- */
    prepare(&c, true);
    for (int k = 0; k < 16; k++) {
        c.v[k] = (uint8_t)(0xC0 + k);
    }
    run(&c, 0xFF75); /* save v0..vF */
    for (int k = 0; k < 16; k++) {
        c.v[k] = 0;
    }
    run(&c, 0xFF85); /* load v0..vF */
    check(c.v[0] == 0xC0 && c.v[15] == 0xCF,
          "FX75/FX85 store and load all 16 flags in XO-CHIP");

    /* ---- audio pattern and pitch ---- */
    prepare(&c, true);
    c.i = 0x0800;
    for (int k = 0; k < 16; k++) {
        c.memory[0x800 + k] = (uint8_t)(k + 1);
    }
    run(&c, 0xF002);
    check(memcmp(c.audio_pattern, &c.memory[0x800], 16) == 0,
          "F002 copies 16 bytes into the audio pattern buffer");
    check(c.audio_pitch == 64, "the default audio pitch is 64 (4000 Hz)");
    c.v[2] = 200;
    run(&c, 0xF23A);
    check(c.audio_pitch == 200, "FX3A sets the audio pitch from VX");
    c.memory[0x800] = 0xFF;
    check(c.audio_pattern[0] == 1,
          "the pattern buffer is a copy, not a view of memory");

    /* ---- mode switches clear the screen in XO-CHIP ---- */
    prepare(&c, true);
    c.display[0] = 1;
    run(&c, 0x00FE);
    check(c.hires == false && pixel(&c, 0, 0) == 0,
          "00FE clears the screen in XO-CHIP mode");

    /* ---- everything above stays unavailable without XO-CHIP ---- */
    prepare(&c, false);
    c.i = 0x0342;
    run_long(&c, 0xF000, 0x1234);
    check(c.i == 0x0342 && c.pc == 0x0202,
          "F000 is an unknown 2-byte opcode without XO-CHIP");

    prepare(&c, false);
    c.v[0] = 0;
    c.v[1] = 0;
    c.i = 0x0400;
    c.memory[0x400] = 0xFF;
    run(&c, 0xF201);
    run(&c, 0xD011);
    check(c.plane_mask == 1 && pixel(&c, 0, 0) == 1,
          "FN01 is ignored and drawing stays on plane 1 without XO-CHIP");

    prepare(&c, false);
    c.i = 0x0400;
    run(&c, 0xF002);
    check(c.audio_pattern[0] == 0 && c.audio_pitch == 64,
          "F002/FX3A are unknown without XO-CHIP");

    prepare(&c, false);
    chip8_enable_schip(&c);
    c.i = 0x0400;
    c.v[0] = 200;
    run(&c, 0xF002);
    run(&c, 0xF03A);
    check(c.audio_pattern[0] == 0 && c.audio_pitch == 64,
          "F002/FX3A are unknown with SCHIP but without XO-CHIP");

    /* Data access stays inside 4 KB without XO-CHIP. */
    prepare(&c, false);
    c.i = 0x1000;
    c.v[0] = 0x55;
    c.memory[0x1000] = 0x99;
    run(&c, 0xF065);
    check(c.v[0] == 0x55, "FX65 ignores addresses above 4 KB without XO-CHIP");

    /* 00E0 with no plane selected clears nothing. */
    prepare(&c, true);
    c.display[0] = 3;
    run(&c, 0xF001); /* plane 0 */
    run(&c, 0x00E0);
    check(pixel(&c, 0, 0) == 3, "00E0 with plane 0 clears nothing");

    /* All skip opcodes share the double-wide F000 handling: 9XY0 here. */
    prepare(&c, true);
    c.v[0] = 0;
    c.v[1] = 1;
    c.memory[0x200] = 0x90; /* 9XY0 V0, V1: taken */
    c.memory[0x201] = 0x10;
    c.memory[0x202] = 0xF0;
    c.memory[0x203] = 0x00;
    c.memory[0x204] = 0xAB;
    c.memory[0x205] = 0xCD;
    chip8_cycle(&c);
    check(c.pc == 0x0206 && c.i == 0,
          "9XY0 also skips the whole F000 NNNN instruction");

    if (failures == 0) {
        printf("all XO-CHIP checks passed\n");
        return 0;
    }
    printf("%d XO-CHIP check(s) failed\n", failures);
    return 1;
}
