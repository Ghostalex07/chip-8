#include "debug.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "disasm.h"

#define DEBUG_MAX_BREAKPOINTS 8
#define DEBUG_FRAME_CYCLES 10
#define DEBUG_MAX_RUN 10000000

typedef struct {
    uint16_t addresses[DEBUG_MAX_BREAKPOINTS];
    int count;
} Breakpoints;

static bool is_breakpoint(const Breakpoints *breaks, uint16_t pc)
{
    for (int k = 0; k < breaks->count; k++) {
        if (breaks->addresses[k] == pc) {
            return true;
        }
    }
    return false;
}

static void print_disassembly(const Chip8 *chip8, uint16_t address)
{
    char line[128];
    chip8_disassemble(chip8, address, line, sizeof line);
    printf("%04X  %s\n", (unsigned)address, line);
}

static void print_registers(const Chip8 *chip8)
{
    printf("PC=0x%04X I=0x%04X SP=%u DT=%u ST=%u\n",
           (unsigned)chip8->pc, (unsigned)chip8->i,
           (unsigned)chip8->sp, (unsigned)chip8->delay_timer,
           (unsigned)chip8->sound_timer);
    for (int row = 0; row < 4; row++) {
        for (int col = 0; col < 4; col++) {
            int reg = row * 4 + col;
            printf("V%X=%02X ", reg, chip8->v[reg]);
        }
        printf("\n");
    }
}

static void dump_memory(const Chip8 *chip8, unsigned address, unsigned count)
{
    for (unsigned row = 0; row < count; row += 16) {
        printf("%04X:", address + row);
        for (unsigned col = 0; col < 16 && row + col < count; col++) {
            printf(" %02X", chip8->memory[(address + row + col) & 0xFFFF]);
        }
        printf("\n");
    }
}

/* Runs up to `cycles` instructions, stopping on a breakpoint or 00FD.
 * Returns false when it stopped early. */
static bool run_cycles(Chip8 *chip8, const Breakpoints *breaks, unsigned cycles)
{
    for (unsigned k = 0; k < cycles; k++) {
        if (is_breakpoint(breaks, chip8->pc)) {
            printf("Breakpoint hit at ");
            print_disassembly(chip8, chip8->pc);
            return false;
        }
        chip8_cycle(chip8);
        if (chip8->exit_requested) {
            printf("Program requested exit.\n");
            return false;
        }
    }
    return true;
}

static void run_frames(Chip8 *chip8, const Breakpoints *breaks, unsigned frames,
                       bool *stopped)
{
    for (unsigned frame = 0; frame < frames && !*stopped; frame++) {
        if (!run_cycles(chip8, breaks, DEBUG_FRAME_CYCLES)) {
            *stopped = true;
            return;
        }
        chip8_frame_end(chip8);
        chip8_tick_timers(chip8);
    }
}

static unsigned long parse_number(const char *text, unsigned long fallback)
{
    if (text == NULL) {
        return fallback;
    }
    char *end = NULL;
    unsigned long value = strtoul(text, &end, 16);
    return (end != text) ? value : fallback;
}

int chip8_debug_repl(Chip8 *chip8, const char *rom_path)
{
    Breakpoints breaks;
    memset(&breaks, 0, sizeof breaks);
    bool stopped = false;

    printf("CHIP-8 debugger. Type 'help' for commands.\n");
    print_disassembly(chip8, chip8->pc);

    char line[256];
    while (true) {
        printf("(chip8) ");
        fflush(stdout);
        if (fgets(line, sizeof line, stdin) == NULL) {
            break; /* EOF (scripted input) */
        }
        char *command = strtok(line, " \t\r\n");
        if (command == NULL) {
            continue;
        }
        if (strcmp(command, "quit") == 0 || strcmp(command, "exit") == 0 ||
            strcmp(command, "q") == 0) {
            break;
        }
        if (strcmp(command, "help") == 0 || strcmp(command, "?") == 0) {
            printf("step [n]      execute n instructions (default 1)\n");
            printf("run [frames]  execute frames at 10 cycles each (default 1)\n");
            printf("continue      run until a breakpoint or 10M instructions\n");
            printf("break ADDR    add a breakpoint (hex); delete ADDR removes it\n");
            printf("breaks        list breakpoints\n");
            printf("regs          print registers, PC, I, SP and timers\n");
            printf("disasm [ADDR] [n]  disassemble n instructions (default 8)\n");
            printf("mem ADDR [n]  hex dump n bytes (default 16)\n");
            printf("reset         reload the ROM\n");
            continue;
        }
        if (strcmp(command, "regs") == 0) {
            print_registers(chip8);
            continue;
        }
        if (strcmp(command, "step") == 0) {
            char *arg = strtok(NULL, " \t\r\n");
            unsigned long count = parse_number(arg, 1);
            if (count > DEBUG_MAX_RUN) {
                count = DEBUG_MAX_RUN;
            }
            if (!run_cycles(chip8, &breaks, (unsigned)count)) {
                stopped = true;
            }
            print_disassembly(chip8, chip8->pc);
            continue;
        }
        if (strcmp(command, "run") == 0) {
            char *arg = strtok(NULL, " \t\r\n");
            unsigned long frames = parse_number(arg, 1);
            if (frames > DEBUG_MAX_RUN / DEBUG_FRAME_CYCLES) {
                frames = DEBUG_MAX_RUN / DEBUG_FRAME_CYCLES;
            }
            run_frames(chip8, &breaks, (unsigned)frames, &stopped);
            print_disassembly(chip8, chip8->pc);
            continue;
        }
        if (strcmp(command, "continue") == 0 || strcmp(command, "c") == 0) {
            if (!run_cycles(chip8, &breaks, DEBUG_MAX_RUN)) {
                stopped = true;
            }
            print_disassembly(chip8, chip8->pc);
            continue;
        }
        if (strcmp(command, "break") == 0) {
            char *arg = strtok(NULL, " \t\r\n");
            if (arg == NULL) {
                printf("usage: break ADDR\n");
                continue;
            }
            if (breaks.count >= DEBUG_MAX_BREAKPOINTS) {
                printf("breakpoint table is full\n");
                continue;
            }
            unsigned long address = parse_number(arg, 0x200);
            breaks.addresses[breaks.count++] = (uint16_t)(address & 0xFFFF);
            printf("breakpoint at 0x%04X\n", (unsigned)(address & 0xFFFF));
            continue;
        }
        if (strcmp(command, "delete") == 0) {
            char *arg = strtok(NULL, " \t\r\n");
            unsigned long address = parse_number(arg, 0xFFFF);
            for (int k = 0; k < breaks.count; k++) {
                if (breaks.addresses[k] == (uint16_t)address) {
                    breaks.addresses[k] = breaks.addresses[--breaks.count];
                    printf("breakpoint removed\n");
                    break;
                }
            }
            continue;
        }
        if (strcmp(command, "breaks") == 0) {
            if (breaks.count == 0) {
                printf("no breakpoints\n");
            }
            for (int k = 0; k < breaks.count; k++) {
                printf("0x%04X\n", (unsigned)breaks.addresses[k]);
            }
            continue;
        }
        if (strcmp(command, "disasm") == 0) {
            char *arg = strtok(NULL, " \t\r\n");
            unsigned long address = parse_number(arg, chip8->pc);
            char *count_arg = strtok(NULL, " \t\r\n");
            unsigned long count = parse_number(count_arg, 8);
            for (unsigned long k = 0; k < count; k++) {
                char text[128];
                int size = chip8_disassemble(chip8, (uint16_t)(address & 0xFFFF),
                                             text, sizeof text);
                printf("%04X  %s\n", (unsigned)(address & 0xFFFF), text);
                address += (unsigned long)size;
            }
            continue;
        }
        if (strcmp(command, "mem") == 0) {
            char *arg = strtok(NULL, " \t\r\n");
            if (arg == NULL) {
                printf("usage: mem ADDR [n]\n");
                continue;
            }
            unsigned long address = parse_number(arg, chip8->pc);
            char *count_arg = strtok(NULL, " \t\r\n");
            unsigned long count = parse_number(count_arg, 16);
            if (count > 4096) {
                count = 4096;
            }
            dump_memory(chip8, (unsigned)(address & 0xFFFF), (unsigned)count);
            continue;
        }
        if (strcmp(command, "reset") == 0) {
            chip8_init(chip8);
            if (!chip8_load_rom(chip8, rom_path)) {
                printf("reset failed\n");
                return 1;
            }
            stopped = false;
            breaks.count = 0;
            printf("ROM reloaded\n");
            print_disassembly(chip8, chip8->pc);
            continue;
        }
        printf("unknown command '%s' (try 'help')\n", command);
    }
    (void)stopped;
    return 0;
}
