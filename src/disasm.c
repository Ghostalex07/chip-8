#include "disasm.h"

#include <stdio.h>

static unsigned int byte_at(const Chip8 *chip8, uint16_t address)
{
    /* The core always owns a full 64 KB address space, so a uint16_t index
     * is always in range (and wraps at 0xFFFF like the machine does). */
    return chip8->memory[address];
}

static unsigned int word_at(const Chip8 *chip8, uint16_t address)
{
    return (byte_at(chip8, address) << 8) |
           byte_at(chip8, (uint16_t)(address + 1));
}

int chip8_disassemble(const Chip8 *chip8, uint16_t address, char *buffer,
                      size_t size)
{
    const unsigned int opcode = word_at(chip8, address);
    const unsigned int nnn = opcode & 0x0FFFu;
    const unsigned int nn = opcode & 0x00FFu;
    const unsigned int n = opcode & 0x000Fu;
    const unsigned int x = (opcode >> 8) & 0x0Fu;
    const unsigned int y = (opcode >> 4) & 0x0Fu;

    switch ((opcode >> 12) & 0x0Fu) {
    case 0x0:
        if (opcode == 0x00E0) {
            snprintf(buffer, size, "CLS");
        } else if (opcode == 0x00EE) {
            snprintf(buffer, size, "RET");
        } else if (chip8->schip && opcode == 0x00FB) {
            snprintf(buffer, size, "SCR");
        } else if (chip8->schip && opcode == 0x00FC) {
            snprintf(buffer, size, "SCL");
        } else if (chip8->schip && opcode == 0x00FD) {
            snprintf(buffer, size, "EXIT");
        } else if (chip8->schip && opcode == 0x00FE) {
            snprintf(buffer, size, "LOW");
        } else if (chip8->schip && opcode == 0x00FF) {
            snprintf(buffer, size, "HIGH");
        } else if (chip8->schip && (opcode & 0xFFF0u) == 0x00C0u) {
            snprintf(buffer, size, "SCD %u", n);
        } else if (chip8->xochip && (opcode & 0xFFF0u) == 0x00D0u) {
            snprintf(buffer, size, "SCU %u", n);
        } else {
            snprintf(buffer, size, "SYS 0x%03X", nnn);
        }
        return 2;

    case 0x1:
        snprintf(buffer, size, "JP 0x%03X", nnn);
        return 2;

    case 0x2:
        snprintf(buffer, size, "CALL 0x%03X", nnn);
        return 2;

    case 0x3:
        snprintf(buffer, size, "SE V%X, 0x%02X", x, nn);
        return 2;

    case 0x4:
        snprintf(buffer, size, "SNE V%X, 0x%02X", x, nn);
        return 2;

    case 0x5:
        if (chip8->xochip && n == 2) {
            snprintf(buffer, size, "SAVE V%X-V%X", x, y);
        } else if (chip8->xochip && n == 3) {
            snprintf(buffer, size, "LOAD V%X-V%X", x, y);
        } else if (n == 0) {
            snprintf(buffer, size, "SE V%X, V%X", x, y);
        } else {
            snprintf(buffer, size, "DW 0x%04X", opcode);
        }
        return 2;

    case 0x6:
        snprintf(buffer, size, "LD V%X, 0x%02X", x, nn);
        return 2;

    case 0x7:
        snprintf(buffer, size, "ADD V%X, 0x%02X", x, nn);
        return 2;

    case 0x8:
        switch (n) {
        case 0x0:
            snprintf(buffer, size, "LD V%X, V%X", x, y);
            break;
        case 0x1:
            snprintf(buffer, size, "OR V%X, V%X", x, y);
            break;
        case 0x2:
            snprintf(buffer, size, "AND V%X, V%X", x, y);
            break;
        case 0x3:
            snprintf(buffer, size, "XOR V%X, V%X", x, y);
            break;
        case 0x4:
            snprintf(buffer, size, "ADD V%X, V%X", x, y);
            break;
        case 0x5:
            snprintf(buffer, size, "SUB V%X, V%X", x, y);
            break;
        case 0x6:
            snprintf(buffer, size, "SHR V%X", x);
            break;
        case 0x7:
            snprintf(buffer, size, "SUBN V%X, V%X", x, y);
            break;
        case 0xE:
            snprintf(buffer, size, "SHL V%X", x);
            break;
        default:
            snprintf(buffer, size, "DW 0x%04X", opcode);
            break;
        }
        return 2;

    case 0x9:
        if (n == 0) {
            snprintf(buffer, size, "SNE V%X, V%X", x, y);
        } else {
            snprintf(buffer, size, "DW 0x%04X", opcode);
        }
        return 2;

    case 0xA:
        snprintf(buffer, size, "LD I, 0x%03X", nnn);
        return 2;

    case 0xB:
        snprintf(buffer, size, "JP V0, 0x%03X", nnn);
        return 2;

    case 0xC:
        snprintf(buffer, size, "RND V%X, 0x%02X", x, nn);
        return 2;

    case 0xD:
        snprintf(buffer, size, "DRW V%X, V%X, %u", x, y, n);
        return 2;

    case 0xE:
        if (nn == 0x9E) {
            snprintf(buffer, size, "SKP V%X", x);
        } else if (nn == 0xA1) {
            snprintf(buffer, size, "SKNP V%X", x);
        } else {
            snprintf(buffer, size, "DW 0x%04X", opcode);
        }
        return 2;

    case 0xF:
        if (opcode == 0xF000 && chip8->xochip) {
            snprintf(buffer, size, "LD I, 0x%04X",
                     word_at(chip8, (uint16_t)(address + 2)));
            return 4;
        }
        if (chip8->xochip && nn == 0x01) {
            snprintf(buffer, size, "PLANE %u", x);
        } else if (chip8->xochip && nn == 0x02) {
            snprintf(buffer, size, "AUDIO");
        } else if (chip8->xochip && nn == 0x3A) {
            snprintf(buffer, size, "PITCH V%X", x);
        } else {
            switch (nn) {
            case 0x07:
                snprintf(buffer, size, "LD V%X, DT", x);
                break;
            case 0x0A:
                snprintf(buffer, size, "LD V%X, K", x);
                break;
            case 0x15:
                snprintf(buffer, size, "LD DT, V%X", x);
                break;
            case 0x18:
                snprintf(buffer, size, "LD ST, V%X", x);
                break;
            case 0x1E:
                snprintf(buffer, size, "ADD I, V%X", x);
                break;
            case 0x29:
                snprintf(buffer, size, "LD F, V%X", x);
                break;
            case 0x30:
                snprintf(buffer, size, "LD HF, V%X", x);
                break;
            case 0x33:
                snprintf(buffer, size, "LD B, V%X", x);
                break;
            case 0x55:
                snprintf(buffer, size, "LD [I], V%X", x);
                break;
            case 0x65:
                snprintf(buffer, size, "LD V%X, [I]", x);
                break;
            case 0x75:
                snprintf(buffer, size, "LD R, V%X", x);
                break;
            case 0x85:
                snprintf(buffer, size, "LD V%X, R", x);
                break;
            default:
                snprintf(buffer, size, "DW 0x%04X", opcode);
                break;
            }
        }
        return 2;

    default:
        snprintf(buffer, size, "DW 0x%04X", opcode);
        return 2;
    }
}
