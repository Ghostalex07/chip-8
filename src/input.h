#ifndef INPUT_H
#define INPUT_H

#include <stdbool.h>

#include <SDL.h>

#include "chip8.h"

/*
 * Keyboard and game controller: translates both to the CHIP-8 hex keypad
 * and detects the emulator shortcuts (ESC, F3 palette, F11/Alt+Enter,
 * Space, M, F4, F5, F9, F12, Tab, N, volume, Backspace and the numbered
 * state slots).
 */
typedef struct {
    bool keys[CHIP8_KEY_COUNT]; /* true = pressed (keyboard or controller) */
    bool quit;                  /* true = the emulator should exit */
    bool toggle_fullscreen;     /* F11 or Alt+Enter was pressed */
    bool toggle_pause;          /* Space or controller Start was pressed */
    bool toggle_mute;           /* M was pressed */
    bool save_state;            /* F5 was pressed */
    bool load_state;            /* F9 was pressed */
    bool reset;                 /* F4 was pressed */
    bool screenshot;            /* F12 was pressed */
    bool cycle_palette;         /* F3 was pressed */
    bool toggle_crt;            /* F2 was pressed */
    bool focus_lost;            /* the window lost keyboard focus */
    bool had_focus;             /* focus was gained at least once */
    bool step_frame;            /* N was pressed while paused */
    bool fast_forward_held;     /* Tab or the right shoulder is held */
    bool volume_up;             /* = / keypad + was pressed */
    bool volume_down;           /* - / keypad - was pressed */
    int save_slot;              /* Alt+1..9: 0 = none, else the slot */
    int load_slot;              /* Ctrl+1..9: 0 = none, else the slot */
    bool rewind_held;           /* Backspace or controller Back is held */

    /* Internal state (also used to release SDL resources). */
    bool keyboard_keys[CHIP8_KEY_COUNT];
    bool keyboard_rewind;
    bool controller_rewind;
    bool keyboard_fast_forward;
    bool controller_fast_forward;
    SDL_GameController *controller;
} Input;

/* Sets everything to zero and opens the first available game controller
 * (not having one is not an error). */
void input_init(Input *input);

/* Processes pending SDL events and updates keys/quit/actions. The action
 * flags stay set until the caller consumes them. */
void input_poll(Input *input);

/* Closes the game controller, if any. */
void input_close(Input *input);

/* Remaps CHIP-8 hex key `hex_key` (0..15) to an SDL scancode name, e.g.
 * "X", "Space" or "Left". Returns false if the name is unknown. */
bool input_set_binding(Input *input, int hex_key, const char *scancode_name);

#endif /* INPUT_H */
