#ifndef CONFIG_H
#define CONFIG_H

#include <stdbool.h>
#include <stddef.h>

/*
 * Optional persistent configuration, loaded from
 * $XDG_CONFIG_HOME/chip8/config (or ~/.config/chip8/config) before the
 * command line is parsed. Every field has a "set" flag, so an absent key
 * leaves the built-in default untouched and CLI flags still win.
 *
 * Format: one "key = value" per line, '#' starts a comment. Unknown keys
 * and malformed values print a warning and are ignored.
 */
typedef struct {
    bool set_cycles;
    int cycles;
    bool set_scale;
    int scale;
    bool set_palette;
    char palette[16];
    bool set_volume;
    int volume;
    bool set_autopause;
    bool autopause;
    bool set_fps;
    bool show_fps;
    bool set_schip;
    bool schip;
    bool set_xochip;
    bool xochip;
    bool set_rewind;
    int rewind_frames;
    bool set_vblank;
    bool vblank;
    bool set_mem_inc;
    bool mem_inc;
    bool set_logic_vf;
    bool logic_vf;
    bool set_shift_vy;
    bool shift_vy;
    bool set_jump_v0;
    bool jump_v0;
    bool set_keymap[16];
    char keymap[16][32]; /* SDL scancode names, e.g. "X" or "Space" */
} Chip8Config;

/* Fills buffer with the per-user config path. Returns false when neither
 * XDG_CONFIG_HOME nor HOME is set. */
bool config_default_path(char *buffer, size_t size);

/* Loads path into cfg (which must be zeroed). A missing file is not an
 * error unless `required` is true. Returns false only when the file is
 * required and cannot be read. */
bool config_load(const char *path, Chip8Config *cfg, bool required);

#endif /* CONFIG_H */
