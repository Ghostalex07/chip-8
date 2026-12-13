/* Deterministic opcode fuzzing: fills memory with random bytes and executes
 * millions of random instructions in both plain and XO-CHIP modes, checking
 * the invariants that must always hold (stack bounds, 12/16-bit PC, screen
 * bytes limited to the two plane bits). Run it under ASan/UBSan in CI.
 *
 * Takes no arguments. Exit status 0 = all checks passed. */
#include <stdio.h>
#include <stdlib.h>

#include "chip8.h"

static uint32_t rng = 0x9E3779B9u;

static uint32_t next_random(void)
{
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

static int failures = 0;

static void check(bool ok, const char *name)
{
    if (!ok) {
        printf("FAIL  %s\n", name);
        failures++;
    }
}

static void exercise(bool xochip, int cycles)
{
    Chip8 c;
    chip8_init(&c);
    if (xochip) {
        chip8_enable_xochip(&c);
    }
    c.quirks.display_waits_for_vblank = false;

    for (int address = CHIP8_PROGRAM_START; address < CHIP8_MEMORY_SIZE; address++) {
        c.memory[address] = (uint8_t)next_random();
    }
    /* Keep the test bounded even if it lands on FX0A: randomize the keys
     * periodically so a wait can complete. */

    for (int i = 0; i < cycles; i++) {
        if (i % 7 == 0) {
            for (int key = 0; key < CHIP8_KEY_COUNT; key++) {
                c.keys[key] = (next_random() & 1) != 0;
            }
        }
        chip8_cycle(&c);
        if (i % 10 == 9) {
            chip8_frame_end(&c);
            chip8_tick_timers(&c);
        }
        if (i % 1000 == 0) {
            check(c.sp <= CHIP8_STACK_DEPTH, "stack pointer stays in range");
            check(xochip || c.pc <= 0x0FFF, "plain PC stays 12-bit");
            for (int pixel = 0; pixel < CHIP8_SCREEN_WIDTH * CHIP8_SCREEN_HEIGHT;
                 pixel++) {
                if (c.display[pixel] > 3) {
                    check(false, "screen byte is a two-plane mask");
                    printf("FAIL  screen byte %u at pixel %d\n",
                           (unsigned)c.display[pixel], pixel);
                    failures++;
                    return;
                }
            }
        }
    }
}

int main(void)
{
    /* Unknown-opcode reports are expected: keep them out of the test log. */
    if (freopen("tests/.build/fuzz.stderr", "w", stderr) == NULL) {
        printf("FAIL  could not capture stderr\n");
        return 1;
    }

    exercise(false, 500000);
    exercise(true, 1000000);

    if (failures == 0) {
        printf("fuzz invariants held for 1.5M random instructions\n");
        return 0;
    }
    printf("%d fuzz invariant failure(s)\n", failures);
    return 1;
}
