#ifndef DEBUG_H
#define DEBUG_H

#include "chip8.h"

/* Terminal debugger: a small headless REPL used by --debug. Commands are
 * typed on stdin and results go to stdout, so it can be scripted:
 * step, run, continue, break, delete, breaks, regs, disasm, mem, reset,
 * help and quit. Returns 0 unless the ROM cannot be reloaded on reset. */
int chip8_debug_repl(Chip8 *chip8, const char *rom_path);

#endif /* DEBUG_H */
