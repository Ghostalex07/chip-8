#include "display.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Colour presets: background, plane 1, plane 2, both planes. */
static const struct {
    const char *name;
    uint32_t colors[4];
} display_palettes[] = {
    { "white", { 0xFF000000u, 0xFFFFFFFFu, 0xFF00E5FFu, 0xFFFFE14Du } },
    { "green", { 0xFF0B1A0Bu, 0xFF77FF77u, 0xFF33AA33u, 0xFFCCFFCCu } },
    { "amber", { 0xFF1A0F00u, 0xFFFFB000u, 0xFFFF6600u, 0xFFFFE080u } },
    { "blue",  { 0xFF000A1Au, 0xFF66CCFFu, 0xFF3366FFu, 0xFFB3E6FFu } },
};

int display_palette_count(void)
{
    return (int)(sizeof display_palettes / sizeof display_palettes[0]);
}

const char *display_palette_name(int index)
{
    if (index < 0 || index >= display_palette_count()) {
        return "white";
    }
    return display_palettes[index].name;
}

int display_palette_find(const char *name)
{
    for (int k = 0; k < display_palette_count(); k++) {
        if (strcmp(name, display_palettes[k].name) == 0) {
            return k;
        }
    }
    return -1;
}

void display_set_palette(Display *display, int index)
{
    if (index < 0 || index >= display_palette_count()) {
        index = 0;
    }
    memcpy(display->palette, display_palettes[index].colors,
           sizeof display->palette);
}

bool display_init(Display *display, int scale)
{
    memset(display, 0, sizeof(*display));
    display_set_palette(display, 0);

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
    uint32_t pixels[CHIP8_SCREEN_WIDTH * CHIP8_SCREEN_HEIGHT];
    const size_t count = sizeof(pixels) / sizeof(pixels[0]);

    for (size_t k = 0; k < count; k++) {
        pixels[k] = display->palette[framebuffer[k] & 0x03];
    }

    if (SDL_UpdateTexture(display->texture, NULL, pixels,
                          CHIP8_SCREEN_WIDTH * (int)sizeof(uint32_t)) != 0) {
        fprintf(stderr, "Could not update the texture: %s\n", SDL_GetError());
        return;
    }
    SDL_RenderClear(display->renderer);
    SDL_RenderCopy(display->renderer, display->texture, NULL, NULL);
    if (display->crt) {
        /* One dark line every other physical row: a cheap scanline effect. */
        SDL_SetRenderDrawBlendMode(display->renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(display->renderer, 0, 0, 0, 90);
        for (int y = 1; y < CHIP8_SCREEN_HEIGHT; y += 2) {
            SDL_Rect line = {0, y, CHIP8_SCREEN_WIDTH, 1};
            SDL_RenderFillRect(display->renderer, &line);
        }
    }
    SDL_RenderPresent(display->renderer);
}

void display_set_crt(Display *display, bool enabled)
{
    display->crt = enabled;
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

void display_palette_rgb(const Display *display, uint32_t out[4])
{
    memcpy(out, display->palette, sizeof display->palette);
}

bool display_save_bmp(const Display *display, const uint8_t *framebuffer,
                      const char *path)
{
    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormat(
        0, CHIP8_SCREEN_WIDTH, CHIP8_SCREEN_HEIGHT, 32, SDL_PIXELFORMAT_ARGB8888);
    if (surface == NULL) {
        fprintf(stderr, "Could not create the screenshot surface: %s\n",
                SDL_GetError());
        return false;
    }
    const int pitch = surface->pitch / (int)sizeof(uint32_t);
    uint32_t *pixels = (uint32_t *)surface->pixels;
    for (int y = 0; y < CHIP8_SCREEN_HEIGHT; y++) {
        for (int x = 0; x < CHIP8_SCREEN_WIDTH; x++) {
            pixels[y * pitch + x] =
                display->palette[framebuffer[y * CHIP8_SCREEN_WIDTH + x] & 0x03];
        }
    }
    const bool ok = SDL_SaveBMP(surface, path) == 0;
    if (!ok) {
        fprintf(stderr, "Could not save the screenshot '%s': %s\n",
                path, SDL_GetError());
    }
    SDL_FreeSurface(surface);
    return ok;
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
