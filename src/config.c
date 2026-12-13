#include "config.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *trim(char *text)
{
    while (*text != '\0' && isspace((unsigned char)*text)) {
        text++;
    }
    char *end = text + strlen(text);
    while (end > text && isspace((unsigned char)end[-1])) {
        *--end = '\0';
    }
    return text;
}

static bool parse_bool(const char *text, bool *out)
{
    if (strcmp(text, "true") == 0 || strcmp(text, "1") == 0 ||
        strcmp(text, "yes") == 0 || strcmp(text, "on") == 0) {
        *out = true;
        return true;
    }
    if (strcmp(text, "false") == 0 || strcmp(text, "0") == 0 ||
        strcmp(text, "no") == 0 || strcmp(text, "off") == 0) {
        *out = false;
        return true;
    }
    return false;
}

static bool parse_int(const char *text, int min, int max, int *out)
{
    char *end;
    errno = 0;
    long value = strtol(text, &end, 10);
    if (errno != 0 || end == text || value < min || value > max) {
        return false;
    }
    while (*end != '\0' && isspace((unsigned char)*end)) {
        end++;
    }
    if (*end != '\0') {
        return false;
    }
    *out = (int)value;
    return true;
}

/* Parses "key0".."keyf" (case-insensitive) into a keypad index, or -1. */
static int keymap_index(const char *key)
{
    if (strncmp(key, "key", 3) != 0 || key[3] == '\0' || key[4] != '\0') {
        return -1;
    }
    char digit = (char)tolower((unsigned char)key[3]);
    if (digit >= '0' && digit <= '9') {
        return digit - '0';
    }
    if (digit >= 'a' && digit <= 'f') {
        return 10 + (digit - 'a');
    }
    return -1;
}

bool config_default_path(char *buffer, size_t size)
{
    const char *base = getenv("XDG_CONFIG_HOME");
    if (base != NULL && base[0] != '\0') {
        snprintf(buffer, size, "%s/chip8/config", base);
        return true;
    }
    base = getenv("HOME");
    if (base == NULL || base[0] == '\0') {
        return false;
    }
    snprintf(buffer, size, "%s/.config/chip8/config", base);
    return true;
}

bool config_load(const char *path, Chip8Config *cfg, bool required)
{
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        if (!required) {
            return true; /* no config: built-in defaults */
        }
        fprintf(stderr, "Could not open config '%s': %s\n", path, strerror(errno));
        return false;
    }

    char line[256];
    int line_number = 0;
    while (fgets(line, sizeof line, file) != NULL) {
        line_number++;
        char *text = trim(line);
        if (text[0] == '\0' || text[0] == '#') {
            continue;
        }
        char *equals = strchr(text, '=');
        if (equals == NULL) {
            fprintf(stderr, "config:%d: missing '='\n", line_number);
            continue;
        }
        *equals = '\0';
        char *key = trim(text);
        char *value = trim(equals + 1);
        char *comment = strchr(value, '#');
        if (comment != NULL) {
            *comment = '\0';
            value = trim(value);
        }

        bool ok = true;
        if (strcmp(key, "cycles") == 0) {
            ok = parse_int(value, 1, 100000, &cfg->cycles);
            cfg->set_cycles = ok;
        } else if (strcmp(key, "scale") == 0) {
            ok = parse_int(value, 2, 1000, &cfg->scale);
            cfg->set_scale = ok;
        } else if (strcmp(key, "palette") == 0) {
            if (value[0] != '\0' && strlen(value) < sizeof cfg->palette) {
                snprintf(cfg->palette, sizeof cfg->palette, "%s", value);
                cfg->set_palette = true;
            } else {
                ok = false;
            }
        } else if (strcmp(key, "volume") == 0) {
            ok = parse_int(value, 0, 4, &cfg->volume);
            cfg->set_volume = ok;
        } else if (strcmp(key, "autopause") == 0) {
            ok = parse_bool(value, &cfg->autopause);
            cfg->set_autopause = ok;
        } else if (strcmp(key, "fps") == 0) {
            ok = parse_bool(value, &cfg->show_fps);
            cfg->set_fps = ok;
        } else if (strcmp(key, "schip") == 0) {
            ok = parse_bool(value, &cfg->schip);
            cfg->set_schip = ok;
        } else if (strcmp(key, "xo") == 0) {
            ok = parse_bool(value, &cfg->xochip);
            cfg->set_xochip = ok;
        } else if (strcmp(key, "rewind") == 0) {
            ok = parse_int(value, 0, 3600, &cfg->rewind_frames);
            cfg->set_rewind = ok;
        } else if (strcmp(key, "vblank") == 0) {
            ok = parse_bool(value, &cfg->vblank);
            cfg->set_vblank = ok;
        } else if (strcmp(key, "mem_inc") == 0) {
            ok = parse_bool(value, &cfg->mem_inc);
            cfg->set_mem_inc = ok;
        } else if (strcmp(key, "logic_vf") == 0) {
            ok = parse_bool(value, &cfg->logic_vf);
            cfg->set_logic_vf = ok;
        } else if (strcmp(key, "shift_vy") == 0) {
            ok = parse_bool(value, &cfg->shift_vy);
            cfg->set_shift_vy = ok;
        } else if (strcmp(key, "jump_v0") == 0) {
            ok = parse_bool(value, &cfg->jump_v0);
            cfg->set_jump_v0 = ok;
        } else {
            int index = keymap_index(key);
            if (index >= 0) {
                if (value[0] != '\0' &&
                    strlen(value) < sizeof cfg->keymap[index]) {
                    snprintf(cfg->keymap[index], sizeof cfg->keymap[index],
                             "%s", value);
                    cfg->set_keymap[index] = true;
                } else {
                    ok = false;
                }
            } else {
                fprintf(stderr, "config:%d: unknown key '%s'\n",
                        line_number, key);
                continue;
            }
        }
        if (!ok) {
            fprintf(stderr, "config:%d: invalid value for '%s'\n",
                    line_number, key);
        }
    }
    fclose(file);
    return true;
}
