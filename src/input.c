#include "input.h"

#include <string.h>

#include <SDL.h>

/*
 * CHIP-8 hex keypad (values 0x0–0xF) indexed by the QWERTY key that
 * activates it:
 *
 *   CHIP-8:   1 2 3 C     Keyboard:  1 2 3 4
 *             4 5 6 D                Q W E R
 *             7 8 9 E                A S D F
 *             A 0 B F                Z X C V
 */
static const SDL_Scancode default_keymap[CHIP8_KEY_COUNT] = {
    [0x0] = SDL_SCANCODE_X,
    [0x1] = SDL_SCANCODE_1,
    [0x2] = SDL_SCANCODE_2,
    [0x3] = SDL_SCANCODE_3,
    [0x4] = SDL_SCANCODE_Q,
    [0x5] = SDL_SCANCODE_W,
    [0x6] = SDL_SCANCODE_E,
    [0x7] = SDL_SCANCODE_A,
    [0x8] = SDL_SCANCODE_S,
    [0x9] = SDL_SCANCODE_D,
    [0xA] = SDL_SCANCODE_Z,
    [0xB] = SDL_SCANCODE_C,
    [0xC] = SDL_SCANCODE_4,
    [0xD] = SDL_SCANCODE_R,
    [0xE] = SDL_SCANCODE_F,
    [0xF] = SDL_SCANCODE_V,
};

static SDL_Scancode keymap[CHIP8_KEY_COUNT];

static void clear_keys(Input *input)
{
    for (int k = 0; k < CHIP8_KEY_COUNT; k++) {
        input->keys[k] = false;
        input->keyboard_keys[k] = false;
    }
}

static void open_controller(Input *input)
{
    if (input->controller != NULL) {
        return;
    }
    const int count = SDL_NumJoysticks();
    for (int index = 0; index < count; index++) {
        if (SDL_IsGameController(index)) {
            input->controller = SDL_GameControllerOpen(index);
            return;
        }
    }
}

void input_init(Input *input)
{
    SDL_memset(input, 0, sizeof(*input));
    memcpy(keymap, default_keymap, sizeof keymap);
    open_controller(input);
}

bool input_set_binding(Input *input, int hex_key, const char *scancode_name)
{
    (void)input;
    if (hex_key < 0 || hex_key >= CHIP8_KEY_COUNT || scancode_name == NULL) {
        return false;
    }
    SDL_Scancode scancode = SDL_GetScancodeFromName(scancode_name);
    if (scancode == SDL_SCANCODE_UNKNOWN) {
        return false;
    }
    keymap[hex_key] = scancode;
    return true;
}

/* Returns the CHIP-8 key index, or -1. */
static int scancode_to_chip8(SDL_Scancode scancode)
{
    for (int k = 0; k < CHIP8_KEY_COUNT; k++) {
        if (keymap[k] == scancode) {
            return k;
        }
    }
    return -1;
}

/* Digit 1..9 from the top-row scancodes, or 0. */
static int number_key(SDL_Scancode scancode)
{
    if (scancode >= SDL_SCANCODE_1 && scancode <= SDL_SCANCODE_9) {
        return 1 + (scancode - SDL_SCANCODE_1);
    }
    return 0;
}

static void handle_key_down(Input *input, const SDL_KeyboardEvent *key)
{
    const SDL_Scancode scancode = key->keysym.scancode;

    /* Alt+1..9 save a numbered state, Ctrl+1..9 load one. */
    const int digit = number_key(scancode);
    if (digit != 0) {
        if ((key->keysym.mod & KMOD_ALT) != 0) {
            input->save_slot = digit;
            return;
        }
        if ((key->keysym.mod & KMOD_CTRL) != 0) {
            input->load_slot = digit;
            return;
        }
    }

    switch (scancode) {
    case SDL_SCANCODE_ESCAPE:
        input->quit = true;
        break;
    case SDL_SCANCODE_F4:
        input->reset = true;
        break;
    case SDL_SCANCODE_F11:
        input->toggle_fullscreen = true;
        break;
    case SDL_SCANCODE_F12:
        input->screenshot = true;
        break;
    case SDL_SCANCODE_F3:
        input->cycle_palette = true;
        break;
    case SDL_SCANCODE_F2:
        input->toggle_crt = true;
        break;
    case SDL_SCANCODE_SPACE:
        input->toggle_pause = true;
        break;
    case SDL_SCANCODE_N:
        input->step_frame = true;
        break;
    case SDL_SCANCODE_M:
        input->toggle_mute = true;
        break;
    case SDL_SCANCODE_F5:
        input->save_state = true;
        break;
    case SDL_SCANCODE_F9:
        input->load_state = true;
        break;
    case SDL_SCANCODE_TAB:
        input->keyboard_fast_forward = true;
        break;
    case SDL_SCANCODE_MINUS:
    case SDL_SCANCODE_KP_MINUS:
        input->volume_down = true;
        break;
    case SDL_SCANCODE_EQUALS:
    case SDL_SCANCODE_KP_PLUS:
        input->volume_up = true;
        break;
    case SDL_SCANCODE_BACKSPACE:
        input->keyboard_rewind = true;
        break;
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER:
        if ((key->keysym.mod & KMOD_ALT) != 0) {
            input->toggle_fullscreen = true;
        }
        break;
    default: {
        const int chip8_key = scancode_to_chip8(scancode);
        if (chip8_key >= 0) {
            input->keyboard_keys[chip8_key] = true;
        }
        break;
    }
    }
}

static void handle_key_up(Input *input, const SDL_KeyboardEvent *key)
{
    const SDL_Scancode scancode = key->keysym.scancode;

    if (scancode == SDL_SCANCODE_TAB) {
        input->keyboard_fast_forward = false;
        return;
    }
    if (scancode == SDL_SCANCODE_BACKSPACE) {
        input->keyboard_rewind = false;
        return;
    }
    const int chip8_key = scancode_to_chip8(scancode);
    if (chip8_key >= 0) {
        input->keyboard_keys[chip8_key] = false;
    }
}

static void handle_controller_button(Input *input, const SDL_ControllerButtonEvent *button,
                                     bool down)
{
    switch (button->button) {
    case SDL_CONTROLLER_BUTTON_START:
        if (down) {
            input->toggle_pause = true;
        }
        break;
    case SDL_CONTROLLER_BUTTON_BACK:
        input->controller_rewind = down;
        break;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
        input->controller_fast_forward = down;
        break;
    default:
        break;
    }
}

/* Reads the controller's current pad state into the CHIP-8 keypad. */
static void merge_controller_keys(Input *input)
{
    if (input->controller == NULL) {
        return;
    }
    SDL_GameController *pad = input->controller;

    static const struct {
        SDL_GameControllerButton button;
        int key;
    } buttons[] = {
        { SDL_CONTROLLER_BUTTON_DPAD_UP, 0x2 },
        { SDL_CONTROLLER_BUTTON_DPAD_DOWN, 0x8 },
        { SDL_CONTROLLER_BUTTON_DPAD_LEFT, 0x4 },
        { SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 0x6 },
        { SDL_CONTROLLER_BUTTON_A, 0x5 },
        { SDL_CONTROLLER_BUTTON_B, 0x0 },
        { SDL_CONTROLLER_BUTTON_X, 0x9 },
        { SDL_CONTROLLER_BUTTON_Y, 0x7 },
    };
    for (size_t k = 0; k < sizeof buttons / sizeof buttons[0]; k++) {
        if (SDL_GameControllerGetButton(pad, buttons[k].button)) {
            input->keys[buttons[k].key] = true;
        }
    }

    const Sint16 left_x = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX);
    const Sint16 left_y = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
    if (left_x < -16384) {
        input->keys[0x4] = true;
    } else if (left_x > 16384) {
        input->keys[0x6] = true;
    }
    if (left_y < -16384) {
        input->keys[0x2] = true;
    } else if (left_y > 16384) {
        input->keys[0x8] = true;
    }
}

void input_poll(Input *input)
{
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        switch (event.type) {
        case SDL_QUIT:
            input->quit = true;
            break;

        case SDL_WINDOWEVENT:
            if (event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) {
                input->had_focus = true;
            } else if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                /* A key released while another window has focus never
                 * reaches us, so clear the pad (FX0A would otherwise
                 * wait for a release that already happened). */
                clear_keys(input);
                input->keyboard_rewind = false;
                input->controller_rewind = false;
                input->keyboard_fast_forward = false;
                input->controller_fast_forward = false;
                /* Only autopause if the window ever had focus: headless
                 * drivers never gain it and must keep running. */
                input->focus_lost = input->had_focus;
                input->had_focus = false;
            }
            break;

        case SDL_KEYDOWN:
            if (!event.key.repeat) {
                handle_key_down(input, &event.key);
            }
            break;

        case SDL_KEYUP:
            handle_key_up(input, &event.key);
            break;

        case SDL_CONTROLLERDEVICEADDED:
            open_controller(input);
            break;

        case SDL_CONTROLLERDEVICEREMOVED:
            if (input->controller != NULL &&
                SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(input->controller)) ==
                    event.cdevice.which) {
                SDL_GameControllerClose(input->controller);
                input->controller = NULL;
                input->controller_rewind = false;
                input->controller_fast_forward = false;
            }
            break;

        case SDL_CONTROLLERBUTTONDOWN:
            handle_controller_button(input, &event.cbutton, true);
            break;

        case SDL_CONTROLLERBUTTONUP:
            handle_controller_button(input, &event.cbutton, false);
            break;

        default:
            break;
        }
    }

    /* Merge keyboard and controller into the keypad state. Keys held by the
     * controller survive a keyboard key-up and vice versa. */
    for (int k = 0; k < CHIP8_KEY_COUNT; k++) {
        input->keys[k] = input->keyboard_keys[k];
    }
    merge_controller_keys(input);

    input->rewind_held = input->keyboard_rewind || input->controller_rewind;
    input->fast_forward_held =
        input->keyboard_fast_forward || input->controller_fast_forward;
}

void input_close(Input *input)
{
    if (input->controller != NULL) {
        SDL_GameControllerClose(input->controller);
        input->controller = NULL;
    }
}
