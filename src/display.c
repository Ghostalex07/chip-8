#include "display.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool display_init(Display *display, int scale)
{
    memset(display, 0, sizeof(*display));

    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "Could not initialize SDL video: %s\n", SDL_GetError());
        return false;
    }

    display->window = SDL_CreateWindow(
        "CHIP-8",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        CHIP8_DISPLAY_WIDTH * scale, CHIP8_DISPLAY_HEIGHT * scale,
        SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (display->window == NULL) {
        fprintf(stderr, "Could not create the window: %s\n", SDL_GetError());
        return false;
    }

    display->renderer = SDL_CreateRenderer(
        display->window, -1, SDL_RENDERER_ACCELERATED);
    if (display->renderer == NULL) {
        /* Software rendering also works on headless/dummy video drivers. */
        display->renderer = SDL_CreateRenderer(display->window, -1, 0);
    }
    if (display->renderer == NULL) {
        fprintf(stderr, "Could not create the renderer: %s\n", SDL_GetError());
        SDL_DestroyWindow(display->window);
        display->window = NULL;
        return false;
    }

    /* The renderer always works in physical 128x64 coordinates; the OS
     * scales the result to the window. */
    if (SDL_RenderSetLogicalSize(display->renderer,
                                 CHIP8_SCREEN_WIDTH, CHIP8_SCREEN_HEIGHT) != 0 ||
        SDL_RenderSetIntegerScale(display->renderer, SDL_TRUE) != 0) {
        fprintf(stderr, "Could not configure the renderer: %s\n", SDL_GetError());
        SDL_DestroyRenderer(display->renderer);
        SDL_DestroyWindow(display->window);
        display->renderer = NULL;
        display->window = NULL;
        return false;
    }

    display->texture = SDL_CreateTexture(display->renderer,
                                         SDL_PIXELFORMAT_ARGB8888,
                                         SDL_TEXTUREACCESS_STREAMING,
                                         CHIP8_SCREEN_WIDTH, CHIP8_SCREEN_HEIGHT);
    if (display->texture == NULL) {
        fprintf(stderr, "Could not create the texture: %s\n", SDL_GetError());
        SDL_DestroyRenderer(display->renderer);
        SDL_DestroyWindow(display->window);
        display->renderer = NULL;
        display->window = NULL;
        return false;
    }
    SDL_SetTextureScaleMode(display->texture, SDL_ScaleModeNearest);
    return true;
}

void display_render(Display *display, const uint8_t *framebuffer)
{
    /* XO-CHIP colour planes: background, plane 1 (white), plane 2 (cyan) and
     * the overlap (yellow). Plain CHIP-8 only produces entries 0 and 1. */
    static const uint32_t palette[4] = {
        0xFF000000u, 0xFFFFFFFFu, 0xFF00E5FFu, 0xFFFFE14Du,
    };
    uint32_t pixels[CHIP8_SCREEN_WIDTH * CHIP8_SCREEN_HEIGHT];
    const size_t count = sizeof(pixels) / sizeof(pixels[0]);

    for (size_t k = 0; k < count; k++) {
        pixels[k] = palette[framebuffer[k] & 0x03];
    }

    if (SDL_UpdateTexture(display->texture, NULL, pixels,
                          CHIP8_SCREEN_WIDTH * (int)sizeof(uint32_t)) != 0) {
        fprintf(stderr, "Could not update the texture: %s\n", SDL_GetError());
        return;
    }
    SDL_RenderClear(display->renderer);
    SDL_RenderCopy(display->renderer, display->texture, NULL, NULL);
    SDL_RenderPresent(display->renderer);
}

void display_toggle_fullscreen(Display *display)
{
    Uint32 flags = SDL_GetWindowFlags(display->window);
    Uint32 mode = (flags & SDL_WINDOW_FULLSCREEN_DESKTOP) ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP;
    if (SDL_SetWindowFullscreen(display->window, mode) != 0) {
        fprintf(stderr, "Could not toggle fullscreen: %s\n", SDL_GetError());
    }
}

void display_set_title(Display *display, const char *title)
{
    SDL_SetWindowTitle(display->window, title);
}

void display_destroy(Display *display)
{
    if (display->texture != NULL) {
        SDL_DestroyTexture(display->texture);
        display->texture = NULL;
    }
    if (display->renderer != NULL) {
        SDL_DestroyRenderer(display->renderer);
        display->renderer = NULL;
    }
    if (display->window != NULL) {
        SDL_DestroyWindow(display->window);
        display->window = NULL;
    }
}
