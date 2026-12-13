#ifndef DISASM_H
#define DISASM_H

#include <stddef.h>
#include <stdint.h>

#include "chip8.h"

/*
 * Human-readable disassembler for the instruction at `address`.
 *
 * Writes a NUL-terminated mnemonic to `buffer` (which may include the
 * extension names enabled in the machine) and returns the size of the
 * instruction in bytes: 4 for the XO-CHIP double-wide F000 NNNN, 2 for
 * everything else. The core is not modified; the function only reads
 * memory. Out-of-range addresses render as "???".
 */
int chip8_disassemble(const Chip8 *chip8, uint16_t address, char *buffer,
                      size_t size);

#endif /* DISASM_H */
