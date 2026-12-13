/* Tests for the instruction disassembler (src/disasm.c): every opcode family,
 * the SCHIP and XO-CHIP extensions, double-wide F000 NNNN, and the fallback
 * DW for undefined instructions.
 *
 * Takes no arguments. Exit status 0 = all checks passed. */
#include <stdio.h>
#include <string.h>

#include "chip8.h"
#include "disasm.h"

#define ADDR 0x0200

static int failures = 0;

static void check(bool ok, const char *name)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", name);
    if (!ok) {
        failures++;
    }
}

static void expect(const Chip8 *c, const char *name, const char *text,
                   int size)
{
    char line[128];
    const int got_size = chip8_disassemble(c, ADDR, line, sizeof line);
    const bool ok = got_size == size && strcmp(line, text) == 0;
    check(ok, name);
    if (!ok) {
        printf("      expected \"%s\" (%d), got \"%s\" (%d)\n",
               text, size, line, got_size);
    }
}

static void put(const Chip8 *c, uint16_t opcode)
{
    Chip8 *mutable = (Chip8 *)c;
    mutable->memory[ADDR] = (uint8_t)(opcode >> 8);
    mutable->memory[ADDR + 1] = (uint8_t)(opcode & 0xFF);
}

/* One case per opcode family, on a plain CHIP-8 machine. */
static void test_plain(void)
{
    Chip8 c;
    chip8_init(&c);

    put(&c, 0x00E0); expect(&c, "CLS", "CLS", 2);
    put(&c, 0x00EE); expect(&c, "RET", "RET", 2);
    put(&c, 0x0123); expect(&c, "SYS", "SYS 0x123", 2);
    put(&c, 0x00FB); expect(&c, "00FB is SYS without SCHIP", "SYS 0x0FB", 2);
    put(&c, 0x1234); expect(&c, "JP", "JP 0x234", 2);
    put(&c, 0x2345); expect(&c, "CALL", "CALL 0x345", 2);
    put(&c, 0x3142); expect(&c, "SE byte", "SE V1, 0x42", 2);
    put(&c, 0x4210); expect(&c, "SNE byte", "SNE V2, 0x10", 2);
    put(&c, 0x5120); expect(&c, "SE register", "SE V1, V2", 2);
    put(&c, 0x5122); expect(&c, "5XY2 is DW without XO", "DW 0x5122", 2);
    put(&c, 0x6399); expect(&c, "LD byte", "LD V3, 0x99", 2);
    put(&c, 0x7401); expect(&c, "ADD byte", "ADD V4, 0x01", 2);
    put(&c, 0x8120); expect(&c, "LD register", "LD V1, V2", 2);
    put(&c, 0x8121); expect(&c, "OR", "OR V1, V2", 2);
    put(&c, 0x8122); expect(&c, "AND", "AND V1, V2", 2);
    put(&c, 0x8123); expect(&c, "XOR", "XOR V1, V2", 2);
    put(&c, 0x8124); expect(&c, "ADD register", "ADD V1, V2", 2);
    put(&c, 0x8125); expect(&c, "SUB", "SUB V1, V2", 2);
    put(&c, 0x8126); expect(&c, "SHR", "SHR V1", 2);
    put(&c, 0x8127); expect(&c, "SUBN", "SUBN V1, V2", 2);
    put(&c, 0x812E); expect(&c, "SHL", "SHL V1", 2);
    put(&c, 0x812F); expect(&c, "8XYF is DW", "DW 0x812F", 2);
    put(&c, 0x9120); expect(&c, "SNE register", "SNE V1, V2", 2);
    put(&c, 0x9121); expect(&c, "9XY1 is DW", "DW 0x9121", 2);
    put(&c, 0xA321); expect(&c, "LD I", "LD I, 0x321", 2);
    put(&c, 0xB456); expect(&c, "JP V0", "JP V0, 0x456", 2);
    put(&c, 0xC50F); expect(&c, "RND", "RND V5, 0x0F", 2);
    put(&c, 0xD125); expect(&c, "DRW", "DRW V1, V2, 5", 2);
    put(&c, 0xE39E); expect(&c, "SKP", "SKP V3", 2);
    put(&c, 0xE4A1); expect(&c, "SKNP", "SKNP V4", 2);
    put(&c, 0xE400); expect(&c, "EX00 is DW", "DW 0xE400", 2);
    put(&c, 0xF107); expect(&c, "LD Vx, DT", "LD V1, DT", 2);
    put(&c, 0xF10A); expect(&c, "LD Vx, K", "LD V1, K", 2);
    put(&c, 0xF215); expect(&c, "LD DT, Vx", "LD DT, V2", 2);
    put(&c, 0xF318); expect(&c, "LD ST, Vx", "LD ST, V3", 2);
    put(&c, 0xF41E); expect(&c, "ADD I", "ADD I, V4", 2);
    put(&c, 0xF529); expect(&c, "LD F", "LD F, V5", 2);
    put(&c, 0xF530); expect(&c, "LD HF", "LD HF, V5", 2);
    put(&c, 0xF633); expect(&c, "LD B", "LD B, V6", 2);
    put(&c, 0xF755); expect(&c, "LD [I]", "LD [I], V7", 2);
    put(&c, 0xF765); expect(&c, "LD Vx, [I]", "LD V7, [I]", 2);
    put(&c, 0xF875); expect(&c, "LD R", "LD R, V8", 2);
    put(&c, 0xF885); expect(&c, "LD Vx, R", "LD V8, R", 2);
    put(&c, 0xF099); expect(&c, "FX99 is DW", "DW 0xF099", 2);
    put(&c, 0xF000); expect(&c, "F000 is DW without XO", "DW 0xF000", 2);
}

static void test_schip(void)
{
    Chip8 c;
    chip8_init(&c);
    chip8_enable_schip(&c);

    put(&c, 0x00FB); expect(&c, "SCR", "SCR", 2);
    put(&c, 0x00FC); expect(&c, "SCL", "SCL", 2);
    put(&c, 0x00FD); expect(&c, "EXIT", "EXIT", 2);
    put(&c, 0x00FE); expect(&c, "LOW", "LOW", 2);
    put(&c, 0x00FF); expect(&c, "HIGH", "HIGH", 2);
    put(&c, 0x00C3); expect(&c, "SCD", "SCD 3", 2);
    put(&c, 0x00D3); expect(&c, "SCU is SYS without XO", "SYS 0x0D3", 2);
}

static void test_xochip(void)
{
    Chip8 c;
    chip8_init(&c);
    chip8_enable_xochip(&c);

    put(&c, 0x00D3); expect(&c, "SCU", "SCU 3", 2);
    put(&c, 0x5122); expect(&c, "SAVE range", "SAVE V1-V2", 2);
    put(&c, 0x5343); expect(&c, "LOAD range", "LOAD V3-V4", 2);
    put(&c, 0xF301); expect(&c, "PLANE", "PLANE 3", 2);
    put(&c, 0xF002); expect(&c, "AUDIO", "AUDIO", 2);
    put(&c, 0xF23A); expect(&c, "PITCH", "PITCH V2", 2);

    /* F000 NNNN is double-wide and displays the 16-bit operand. */
    put(&c, 0xF000);
    c.memory[ADDR + 2] = 0xAB;
    c.memory[ADDR + 3] = 0xCD;
    expect(&c, "LD I, long", "LD I, 0xABCD", 4);
}

int main(void)
{
    test_plain();
    test_schip();
    test_xochip();

    if (failures == 0) {
        printf("all disassembler checks passed\n");
        return 0;
    }
    printf("%d disassembler check(s) failed\n", failures);
    return 1;
}
