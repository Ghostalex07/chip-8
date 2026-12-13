#ifndef DISPLAY_H
#define DISPLAY_H

#include <stdbool.h>
#include <SDL.h>

#include "chip8.h"

/*
 * Window and rendering of the physical 128x64 framebuffer with SDL2.
 * The texture is uploaded once per frame and scaled to the window; lores
 * content is already expanded to 2x2 blocks by the core.
 */
typedef struct {
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture *texture;
} Display;

/* Creates the window (64*scale x 32*scale, resizable). Returns false on
 * failure. */
bool display_init(Display *display, int scale);

/* Draws the whole framebuffer into the window. */
void display_render(Display *display, const uint8_t *framebuffer);

/* Toggles between windowed and borderless fullscreen. */
void display_toggle_fullscreen(Display *display);

/* Sets the window title (the caller includes ROM name and status). */
void display_set_title(Display *display, const char *title);

/* Writes the current framebuffer as a 128x64 BMP using the display palette.
 * Returns false and reports an error on failure. */
bool display_save_bmp(const uint8_t *framebuffer, const char *path);

/* Releases window, renderer and texture. */
void display_destroy(Display *display);

#endif /* DISPLAY_H */
