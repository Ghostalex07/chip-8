/* Tests for the keyboard shortcut mapping in src/input.c. SDL events are
 * pushed into the queue directly, so no window or real keyboard is needed.
 *
 * Takes no arguments. Exit status 0 = all checks passed. */
#include <stdio.h>

#include <SDL.h>

#include "chip8.h"
#include "input.h"

static int failures = 0;

static void check(bool ok, const char *name)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", name);
    if (!ok) {
        failures++;
    }
}

static void push_key(Uint32 type, SDL_Scancode scancode, SDL_Keymod mod)
{
    SDL_Event event;
    SDL_zero(event);
    event.type = type;
    event.key.type = type;
    event.key.keysym.scancode = scancode;
    event.key.keysym.sym = SDL_GetKeyFromScancode(scancode);
    event.key.keysym.mod = mod;
    event.key.repeat = 0;
    SDL_PushEvent(&event);
}

static void press(Input *input, SDL_Scancode scancode, SDL_Keymod mod)
{
    push_key(SDL_KEYDOWN, scancode, mod);
    input_poll(input);
}

static void release(Input *input, SDL_Scancode scancode)
{
    push_key(SDL_KEYUP, scancode, KMOD_NONE);
    input_poll(input);
}

int main(void)
{
    if (SDL_Init(SDL_INIT_EVENTS | SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "Could not initialize SDL: %s\n", SDL_GetError());
        return 1;
    }

    Input input;
    input_init(&input);

    press(&input, SDL_SCANCODE_SPACE, KMOD_NONE);
    check(input.toggle_pause, "Space toggles pause");

    press(&input, SDL_SCANCODE_N, KMOD_NONE);
    check(input.step_frame, "N requests a frame step");

    press(&input, SDL_SCANCODE_F4, KMOD_NONE);
    check(input.reset, "F4 requests a reset");

    press(&input, SDL_SCANCODE_F12, KMOD_NONE);
    check(input.screenshot, "F12 requests a screenshot");

    press(&input, SDL_SCANCODE_F3, KMOD_NONE);
    check(input.cycle_palette, "F3 cycles the palette");

    press(&input, SDL_SCANCODE_F5, KMOD_NONE);
    check(input.save_state, "F5 saves a state");
    press(&input, SDL_SCANCODE_F9, KMOD_NONE);
    check(input.load_state, "F9 loads a state");

    press(&input, SDL_SCANCODE_TAB, KMOD_NONE);
    check(input.fast_forward_held, "Tab holds fast-forward");
    release(&input, SDL_SCANCODE_TAB);
    check(!input.fast_forward_held, "releasing Tab stops fast-forward");

    press(&input, SDL_SCANCODE_MINUS, KMOD_NONE);
    check(input.volume_down, "- lowers the volume");
    press(&input, SDL_SCANCODE_EQUALS, KMOD_NONE);
    check(input.volume_up, "= raises the volume");

    press(&input, SDL_SCANCODE_1, KMOD_ALT);
    check(input.save_slot == 1, "Alt+1 selects state slot 1");
    press(&input, SDL_SCANCODE_3, KMOD_CTRL);
    check(input.load_slot == 3, "Ctrl+3 selects load slot 3");

    press(&input, SDL_SCANCODE_W, KMOD_NONE);
    check(input.keys[0x5], "W presses CHIP-8 key 5");
    release(&input, SDL_SCANCODE_W);
    check(!input.keys[0x5], "releasing W releases CHIP-8 key 5");

    press(&input, SDL_SCANCODE_BACKSPACE, KMOD_NONE);
    check(input.rewind_held, "Backspace holds rewind");
    release(&input, SDL_SCANCODE_BACKSPACE);
    check(!input.rewind_held, "releasing Backspace stops rewind");

    press(&input, SDL_SCANCODE_ESCAPE, KMOD_NONE);
    check(input.quit, "Esc quits");

    SDL_Event focus;
    SDL_zero(focus);
    focus.type = SDL_WINDOWEVENT;
    focus.window.event = SDL_WINDOWEVENT_FOCUS_LOST;
    SDL_PushEvent(&focus);
    input_poll(&input);
    check(!input.focus_lost,
          "focus loss without a prior gain is ignored (headless)");

    focus.window.event = SDL_WINDOWEVENT_FOCUS_GAINED;
    SDL_PushEvent(&focus);
    input_poll(&input);
    focus.window.event = SDL_WINDOWEVENT_FOCUS_LOST;
    SDL_PushEvent(&focus);
    input_poll(&input);
    check(input.focus_lost, "focus loss requests autopause");

    input_close(&input);
    SDL_Quit();

    if (failures == 0) {
        printf("all input checks passed\n");
        return 0;
    }
    printf("%d input check(s) failed\n", failures);
    return 1;
}
