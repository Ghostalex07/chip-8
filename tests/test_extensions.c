/* Tests for the CHIP-48/SUPER-CHIP extensions and for CHIP-8 purity when
 * they are disabled: physical 128x64 framebuffer, 2x2 lores pixels, hires
 * DXYN/DXY0 with row-counted VF, mode switching without clearing,
 * scrolling, big fonts, RPL flags, 00FD exit and the SCHIP quirk profile.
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

static void prepare(Chip8 *c, bool schip)
{
    chip8_init(c);
    if (schip) {
        chip8_enable_schip(c);
    }
    /* Drawing tests are deterministic; the vblank park is covered by the
     * suite and would only hide the pixel checks. */
    c->quirks.display_waits_for_vblank = false;
}

static void run_opcode(Chip8 *c, uint16_t opcode)
{
    c->memory[0x200] = (uint8_t)(opcode >> 8);
    c->memory[0x201] = (uint8_t)(opcode & 0xFF);
    c->pc = 0x200;
    chip8_cycle(c);
}

static int pixel(const Chip8 *c, int x, int y)
{
    return c->display[y * CHIP8_SCREEN_WIDTH + x];
}

static int lit_count(const Chip8 *c)
{
    int count = 0;
    for (int k = 0; k < CHIP8_SCREEN_WIDTH * CHIP8_SCREEN_HEIGHT; k++) {
        count += c->display[k] != 0;
    }
    return count;
}

static bool block_2x2_on(const Chip8 *c, int x, int y)
{
    return pixel(c, x, y) && pixel(c, x + 1, y) &&
           pixel(c, x, y + 1) && pixel(c, x + 1, y + 1);
}

int main(void)
{
    Chip8 c;

    /* --- CHIP-8 stays untouched when the extensions are off --- */
    prepare(&c, false);
    c.display[0] = 1;
    run_opcode(&c, 0x00C1); /* SCD without SCHIP: silent no-op */
    check(c.display[0] == 1 && !c.hires && !c.exit_requested,
          "00C1 is a no-op without SCHIP");
    run_opcode(&c, 0x00FB);
    run_opcode(&c, 0x00FD);
    run_opcode(&c, 0x00FF);
    check(c.display[0] == 1 && !c.hires && !c.exit_requested,
          "00FB/00FD/00FF are no-ops without SCHIP");
    run_opcode(&c, 0x00FE);
    check(!c.hires && c.display[0] == 1, "00FE is a no-op without SCHIP");
    c.i = 0x300;
    c.v[0] = 3;
    c.flags[0] = 7;
    run_opcode(&c, 0xF030);
    check(c.i == 0x300, "FX30 is an unknown opcode without SCHIP");
    run_opcode(&c, 0xF075);
    check(c.flags[0] == 7, "FX75 leaves the flags alone without SCHIP");
    run_opcode(&c, 0xF085);
    check(c.v[0] == 3, "FX85 leaves the registers alone without SCHIP");

    /* --- The legacy DXYN v-blank park is still balanced --- */
    prepare(&c, false);
    c.quirks.display_waits_for_vblank = true;
    c.v[0] = 0;
    c.v[1] = 0;
    c.i = 0x300;
    c.memory[0x300] = 0x80;
    run_opcode(&c, 0xD011);
    check(c.waiting_for_frame && c.pc == 0x200,
          "DXYN parks the CPU on the drawn instruction");
    chip8_frame_end(&c);
    check(!c.waiting_for_frame && c.pc == 0x202,
          "chip8_frame_end releases the parked DXYN once");

    /* --- Lores DXYN draws 2x2 physical blocks --- */
    prepare(&c, false);
    c.v[0] = 1;
    c.v[1] = 2;
    c.i = 0x300;
    c.memory[0x300] = 0x80; /* leftmost bit */
    run_opcode(&c, 0xD011); /* DRW V0, V1, 1 */
    check(block_2x2_on(&c, 2, 4) && lit_count(&c) == 4,
          "lores pixel is a 2x2 block at (VX*2, VY*2)");
    check(c.v[0xF] == 0, "lores draw with no overlap clears VF");
    run_opcode(&c, 0xD011);
    check(c.v[0xF] == 1 && lit_count(&c) == 0,
          "lores redraw collides, erases the block and sets VF");

    /* --- Mode switches preserve the framebuffer --- */
    prepare(&c, true);
    c.v[0] = 3;
    c.v[1] = 5;
    c.i = 0x300;
    c.memory[0x300] = 0x80;
    run_opcode(&c, 0xD011);
    run_opcode(&c, 0x00FF);
    check(c.hires && block_2x2_on(&c, 6, 10), "00FF enters hires without clearing");
    run_opcode(&c, 0x00FE);
    check(!c.hires && block_2x2_on(&c, 6, 10), "00FE returns to lores without clearing");

    /* --- Hires 8-pixel rows and clipping --- */
    prepare(&c, true);
    run_opcode(&c, 0x00FF);
    c.v[0] = 0;
    c.v[1] = 0;
    c.i = 0x300;
    c.memory[0x300] = 0x81;
    c.memory[0x301] = 0x42;
    run_opcode(&c, 0xD012);
    check(pixel(&c, 0, 0) && pixel(&c, 7, 0) && pixel(&c, 1, 1) && pixel(&c, 6, 1),
          "hires DXYN draws 8-pixel rows");
    check(c.v[0xF] == 0 && lit_count(&c) == 4,
          "hires DXYN sets VF=0 and draws exactly 4 pixels");

    prepare(&c, true);
    run_opcode(&c, 0x00FF);
    c.v[0] = 127;
    c.v[1] = 63;
    c.i = 0x300;
    c.memory[0x300] = 0xC0;
    c.memory[0x301] = 0xFF; /* completely below the screen */
    run_opcode(&c, 0xD012);
    check(pixel(&c, 127, 63) && lit_count(&c) == 1,
          "hires sprite clips at the right and bottom edges");
    check(c.v[0xF] == 1, "hires VF counts the row clipped by the bottom");

    /* --- Hires DXY0 is a 16x16 sprite, VF counts collided rows --- */
    prepare(&c, true);
    run_opcode(&c, 0x00FF);
    c.v[0] = 0;
    c.v[1] = 0;
    c.i = 0x300;
    for (int row = 0; row < 16; row++) {
        c.memory[0x300 + row * 2] = 0x80;
        c.memory[0x301 + row * 2] = 0x01;
    }
    run_opcode(&c, 0xD010); /* DXY0 */
    check(pixel(&c, 0, 0) && pixel(&c, 15, 0) &&
          pixel(&c, 0, 15) && pixel(&c, 15, 15),
          "hires DXY0 draws a 16x16 sprite from two bytes per row");
    check(c.v[0xF] == 0, "first DXY0 sets VF=0");
    run_opcode(&c, 0xD010);
    check(c.v[0xF] == 16 && lit_count(&c) == 0,
          "redrawing DXY0 collides all 16 rows and sets VF=16");

    /* --- Lores DXY0 is a no-op (VF untouched) --- */
    prepare(&c, true);
    c.v[0] = 0;
    c.v[1] = 0;
    c.v[0xF] = 0x5A;
    c.i = 0x300;
    c.memory[0x300] = 0xFF;
    run_opcode(&c, 0xD010);
    check(lit_count(&c) == 0 && c.v[0xF] == 0x5A,
          "lores DXY0 draws nothing and leaves VF alone");

    /* --- Scrolling: hires uses 4 px, lores 4 logical px = 8 physical --- */
    prepare(&c, true);
    run_opcode(&c, 0x00FF);
    c.display[0] = 1;
    run_opcode(&c, 0x00FB);
    check(!pixel(&c, 0, 0) && pixel(&c, 4, 0) && lit_count(&c) == 1,
          "hires 00FB scrolls right 4 pixels");
    run_opcode(&c, 0x00FC);
    check(pixel(&c, 0, 0), "hires 00FC scrolls left 4 pixels");

    prepare(&c, true);
    c.v[0] = 0;
    c.v[1] = 0;
    c.i = 0x300;
    c.memory[0x300] = 0x80;
    run_opcode(&c, 0xD011);
    run_opcode(&c, 0x00FB);
    check(block_2x2_on(&c, 8, 0) && lit_count(&c) == 4,
          "lores 00FB scrolls 4 logical pixels (8 physical)");
    run_opcode(&c, 0x00C3);
    check(block_2x2_on(&c, 8, 6) && lit_count(&c) == 4,
          "lores 00C3 scrolls down 3 logical rows (6 physical)");

    prepare(&c, true);
    run_opcode(&c, 0x00FF);
    c.display[0] = 1;
    run_opcode(&c, 0x00C2);
    check(!pixel(&c, 0, 0) && pixel(&c, 0, 2) && lit_count(&c) == 1,
          "hires 00C2 scrolls down 2 pixels");

    /* --- Big font: loaded at 0x0A0, FX30 and FX29 select it --- */
    prepare(&c, true);
    check(c.memory[CHIP8_BIG_FONT_START] == 0x3C &&
          c.memory[CHIP8_BIG_FONT_START + CHIP8_BIG_FONT_SIZE - 1] == 0xE0,
          "big font is loaded at 0x0A0");
    c.v[0] = 5;
    run_opcode(&c, 0xF030);
    check(c.i == CHIP8_BIG_FONT_START + 5 * 10, "FX30 points at big digit VX");
    c.v[0] = 0x15;
    run_opcode(&c, 0xF029);
    check(c.i == CHIP8_BIG_FONT_START + 5 * 10,
          "FX29 with VX=0x10-0x19 points at the big font");
    c.v[0] = 0x0A;
    run_opcode(&c, 0xF029);
    check(c.i == CHIP8_FONT_START + 10 * 5, "FX29 with VX<0x10 uses the small font");
    c.v[0] = 0x1A;
    run_opcode(&c, 0xF029);
    check(c.i == CHIP8_FONT_START + 10 * 5,
          "FX29 with VX=0x1A (no big digit) falls back to the small font");

    /* --- RPL flags: FX75/FX85 roundtrip --- */
    prepare(&c, true);
    for (int k = 0; k <= 7; k++) {
        c.v[k] = (uint8_t)(0x10 + k);
    }
    run_opcode(&c, 0xF775);
    check(c.flags[0] == 0x10 && c.flags[7] == 0x17, "FX75 stores V0..V7 in the flags");
    memset(c.v, 0, sizeof(c.v));
    run_opcode(&c, 0xF785);
    check(c.v[0] == 0x10 && c.v[7] == 0x17 && c.v[8] == 0,
          "FX85 restores V0..V7 and leaves V8 alone");

    /* --- 00FD requests exit --- */
    prepare(&c, true);
    run_opcode(&c, 0x00FD);
    check(c.exit_requested, "00FD requests exit");

    /* --- --schip quirk profile --- */
    prepare(&c, true);
    check(c.schip && !c.quirks.shift_copies_vy &&
          !c.quirks.memory_increments_i && !c.quirks.logic_resets_vf &&
          !c.quirks.jump_uses_v0 && !c.quirks.display_waits_for_vblank,
          "SCHIP profile enables modern quirks");

    if (failures == 0) {
        printf("all extension tests passed\n");
        return 0;
    }
    printf("%d extension test(s) failed\n", failures);
    return 1;
}
