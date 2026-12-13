#ifndef CHIP8_H
#define CHIP8_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Fixed sizes of the CHIP-8 machine.
 */
/* XO-CHIP programs may address 64 KB of data through I (code still lives in
 * the low 4 KB, because jumps and calls encode 12-bit addresses). */
#define CHIP8_MEMORY_SIZE 65536
#define CHIP8_PROGRAM_START 0x200
#define CHIP8_FONT_START 0x050
#define CHIP8_FONT_SIZE 80
#define CHIP8_BIG_FONT_START 0x0A0
#define CHIP8_BIG_FONT_SIZE 160
/* 0x0A0..0x13F holds the 16 SUPER-CHIP 8x10 digits (FX29/FX30). CHIP-8
 * programs load at 0x200, so the region is safe, but it is not free
 * scratch space in either mode. */
/* Logical (lores) resolution. One lores pixel is drawn as a 2x2 block in
 * the physical framebuffer. */
#define CHIP8_DISPLAY_WIDTH 64
#define CHIP8_DISPLAY_HEIGHT 32
/* Physical resolution: the single framebuffer behind both modes. */
#define CHIP8_SCREEN_WIDTH 128
#define CHIP8_SCREEN_HEIGHT 64
#define CHIP8_REGISTER_COUNT 16
#define CHIP8_STACK_DEPTH 16
#define CHIP8_KEY_COUNT 16
#define CHIP8_FLAG_COUNT 16

/* Size of the per-instance log that deduplicates cycle-time error
 * messages (each unique (pc, opcode) pair prints at most once). */
#define CHIP8_ERROR_LOG_SIZE 32

/*
 * Quirks: the CHIP-8 specification is ambiguous on several opcodes and
 * modern emulators disagree on the right behavior. They are grouped here
 * in a configuration struct so the behavior can be switched without
 * touching the opcode code. The defaults are the original COSMAC VIP
 * behavior:
 *
 * - shift_copies_vy: on 8XY6/8XYE, if true VY is copied into VX before
 *   shifting (COSMAC VIP); if false VX is shifted in place (SCHIP/modern).
 * - memory_increments_i: on FX55/FX65, if true I ends up pointing at
 *   I + X + 1 after copying the registers (COSMAC VIP); if false I is left
 *   unchanged.
 * - logic_resets_vf: on 8XY1/8XY2/8XY3 (OR/AND/XOR), if true VF is reset
 *   to 0 as a side effect (COSMAC VIP); if false VF is not touched.
 * - jump_uses_v0: on BNNN, if true the jump goes to NNN + V0 (COSMAC VIP);
 *   if false it goes to NNN + VX (SCHIP), where X is the middle nibble.
 * - display_waits_for_vblank: on DXYN, if true each sprite draw blocks
 *   the CPU until the end of the current frame (COSMAC VIP: 30 sprites
 *   cost 30 frames); if false sprites draw instantly (SCHIP/modern).
 *   The host must call chip8_frame_end() once per frame to release the
 *   CPU.
 */
typedef struct {
    bool shift_copies_vy;
    bool memory_increments_i;
    bool logic_resets_vf;
    bool jump_uses_v0;
    bool display_waits_for_vblank;
} Chip8Quirks;

/*
 * Full state of the machine. It does not depend on SDL, so it can be
 * exercised and tested on its own.
 */
typedef struct {
    uint8_t memory[CHIP8_MEMORY_SIZE];
    uint8_t v[CHIP8_REGISTER_COUNT]; /* V0–VF */
    uint16_t i;                      /* index register (16 bits under XO-CHIP) */
    uint16_t pc;                     /* program counter */
    uint16_t stack[CHIP8_STACK_DEPTH];
    uint8_t sp;                      /* number of used stack slots */
    uint8_t delay_timer;
    uint8_t sound_timer;
    /* Physical 128x64 framebuffer. Each byte is a bitmask of drawing
     * planes: bit 0 = plane 1, bit 1 = plane 2. Plain CHIP-8 only ever
     * writes plane 1 (values 0/1); XO-CHIP can enable either or both.
     * In lores mode every logical pixel is a 2x2 block of physical
     * pixels. */
    uint8_t display[CHIP8_SCREEN_WIDTH * CHIP8_SCREEN_HEIGHT];
    bool keys[CHIP8_KEY_COUNT];      /* current state of the hex keypad */
    bool waiting_for_key;            /* true while an FX0A wait is active */
    int waiting_key;                 /* latched key for FX0A, -1 until pressed */
    bool waiting_for_frame;          /* DXYN drawn; CPU blocked until frame end */
    Chip8Quirks quirks;
    uint32_t rng_state;              /* xorshift32 state used by CXNN */
    bool schip;                      /* SUPER-CHIP extensions enabled */
    bool xochip;                     /* XO-CHIP extensions enabled (implies schip) */
    bool hires;                      /* false = 64x32 lores, true = 128x64 hires */
    bool exit_requested;             /* 00FD in SCHIP mode asked to quit */
    uint8_t flags[CHIP8_FLAG_COUNT]; /* SCHIP RPL flags (FX75/FX85) */
    uint8_t plane_mask;              /* XO-CHIP drawing planes (FN01), 0..3 */
    uint8_t audio_pitch;             /* XO-CHIP pattern playback pitch (FX3A) */
    uint8_t audio_pattern[16];       /* XO-CHIP 16-byte audio pattern (F002) */
    /* Cycle-time errors print once per unique (pc, opcode) pair, so a
     * broken ROM looping on a bad instruction cannot flood stderr. */
    uint16_t error_log_pc[CHIP8_ERROR_LOG_SIZE];
    uint16_t error_log_opcode[CHIP8_ERROR_LOG_SIZE];
    uint8_t error_log_count;
} Chip8;

/* Sets up the machine: zeroed memory, font at 0x050, PC at 0x200. */
void chip8_init(Chip8 *chip8);

/* Enables the SUPER-CHIP extensions and selects the modern (SCHIP/Octo)
 * quirk profile: shifts operate on VX, FX55/FX65 do not increment I, logic
 * opcodes leave VF alone, BNNN uses VX and DXYN draws without waiting for
 * the vertical blank. Mode switches keep the screen (SCHIP 1.0 semantics)
 * and DXY0 stays hires-only (SCHIP 1.1). Call it after chip8_init();
 * explicit quirk changes made later still win. */
void chip8_enable_schip(Chip8 *chip8);

/* Enables the XO-CHIP extensions (and SUPER-CHIP underneath): two drawing
 * planes, 64 KB of addressable data, 16-bit I, ranged register loads and
 * stores, long address loads, scroll-up and pattern audio. The modern quirks
 * are the same as chip8_enable_schip. Call it after chip8_init(). */
void chip8_enable_xochip(Chip8 *chip8);

/* Loads a ROM at 0x200. Returns false and prints an error to stderr if the
 * ROM does not exist, is empty, or does not fit in memory. */
bool chip8_load_rom(Chip8 *chip8, const char *path);

/* Executes one instruction (fetch, decode, execute). */
void chip8_cycle(Chip8 *chip8);

/* Decrements the delay and sound timers (call at 60 Hz). */
void chip8_tick_timers(Chip8 *chip8);

/* Releases a CPU blocked by the display_waits_for_vblank quirk (call once
 * per frame, after the frame has been presented). */
void chip8_frame_end(Chip8 *chip8);

#endif /* CHIP8_H */
