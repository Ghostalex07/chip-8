#ifndef INPUT_H
#define INPUT_H

#include <stdbool.h>

#include "chip8.h"

/*
 * Keyboard: translates the QWERTY keyboard to the CHIP-8 hex keypad and
 * detects the emulator shortcuts (ESC, F11/Alt+Enter, Space, M, F5, F9,
 * Backspace).
 */
typedef struct {
    bool keys[CHIP8_KEY_COUNT]; /* true = pressed */
    bool quit;                  /* true = the emulator should exit */
    bool toggle_fullscreen;     /* F11 or Alt+Enter was pressed */
    bool toggle_pause;          /* Space was pressed */
    bool toggle_mute;           /* M was pressed */
    bool save_state;            /* F5 was pressed */
    bool load_state;            /* F9 was pressed */
    bool rewind_held;           /* Backspace is being held down */
} Input;

/* Sets everything to zero. */
void input_init(Input *input);

/* Processes pending SDL events and updates keys/quit/actions. The action
 * flags stay set until the caller consumes them. */
void input_poll(Input *input);

#endif /* INPUT_H */
