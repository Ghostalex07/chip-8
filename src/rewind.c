#include "rewind.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

bool rewind_init(Rewind *rewind, int capacity)
{
    rewind->frames = NULL;
    rewind->capacity = 0;
    rewind->count = 0;
    rewind->next = 0;
    if (capacity <= 0) {
        return true;
    }
    if ((size_t)capacity > (size_t)-1 / sizeof(Chip8)) {
        return false;
    }
    rewind->frames = malloc((size_t)capacity * sizeof(Chip8));
    if (rewind->frames == NULL) {
        return false;
    }
    rewind->capacity = capacity;
    return true;
}

void rewind_close(Rewind *rewind)
{
    free(rewind->frames);
    rewind->frames = NULL;
    rewind->capacity = 0;
    rewind->count = 0;
    rewind->next = 0;
}

void rewind_push(Rewind *rewind, const Chip8 *chip8)
{
    if (rewind->frames == NULL || rewind->capacity <= 0) {
        return;
    }
    rewind->frames[rewind->next] = *chip8;
    rewind->next = (rewind->next + 1) % rewind->capacity;
    if (rewind->count < rewind->capacity) {
        rewind->count++;
    }
}

bool rewind_available(const Rewind *rewind)
{
    return rewind->count > 0;
}

bool rewind_pop(Rewind *rewind, Chip8 *chip8)
{
    if (rewind->count <= 0 || rewind->capacity <= 0) {
        return false;
    }
    rewind->next = (rewind->next - 1 + rewind->capacity) % rewind->capacity;
    *chip8 = rewind->frames[rewind->next];
    rewind->count--;
    return true;
}

void rewind_clear(Rewind *rewind)
{
    rewind->count = 0;
    rewind->next = 0;
}
