/* Tests for src/config.c: parsing every key, comments/whitespace, unknown
 * keys and invalid values being ignored, optional vs required missing files,
 * and the default per-user path.
 *
 * Takes no arguments. Exit status 0 = all checks passed. */
#include <stdio.h>
#include <string.h>

#include "config.h"

#define CONFIG_FILE "tests/.build/config_test.ini"

static int failures = 0;

static void check(bool ok, const char *name)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", name);
    if (!ok) {
        failures++;
    }
}

static bool write_text(const char *path, const char *text)
{
    FILE *file = fopen(path, "w");
    if (file == NULL) {
        return false;
    }
    bool ok = fputs(text, file) >= 0;
    fclose(file);
    return ok;
}

int main(void)
{
    const char *full =
        "# emulator defaults\n"
        "\n"
        "cycles = 20\n"
        "scale   =   4   # inline comment is part of the value?\n"
        "palette = green\n"
        "volume = 2\n"
        "autopause = false\n"
        "fps = true\n"
        "schip = true\n"
        "xo = true\n"
        "rewind = 120\n"
        "vblank = false\n"
        "mem_inc = false\n"
        "logic_vf = false\n"
        "shift_vy = false\n"
        "jump_v0 = true\n"
        "key0 = Q\n"
        "keyF = Space\n";
    check(write_text(CONFIG_FILE, full), "write the config fixture");

    Chip8Config cfg;
    memset(&cfg, 0, sizeof cfg);
    check(config_load(CONFIG_FILE, &cfg, true), "load the config fixture");
    check(cfg.set_cycles && cfg.cycles == 20, "cycles is parsed");
    check(cfg.set_scale && cfg.scale == 4, "scale is parsed");
    check(cfg.set_palette && strcmp(cfg.palette, "green") == 0,
          "palette is parsed");
    check(cfg.set_volume && cfg.volume == 2, "volume is parsed");
    check(cfg.set_autopause && !cfg.autopause, "autopause is parsed");
    check(cfg.set_fps && cfg.show_fps, "fps is parsed");
    check(cfg.set_schip && cfg.schip && cfg.set_xochip && cfg.xochip,
          "schip/xo are parsed");
    check(cfg.set_rewind && cfg.rewind_frames == 120, "rewind is parsed");
    check(cfg.set_vblank && !cfg.vblank, "vblank quirk is parsed");
    check(cfg.set_mem_inc && !cfg.mem_inc, "mem_inc quirk is parsed");
    check(cfg.set_logic_vf && !cfg.logic_vf, "logic_vf quirk is parsed");
    check(cfg.set_shift_vy && !cfg.shift_vy, "shift_vy quirk is parsed");
    check(cfg.set_jump_v0 && cfg.jump_v0, "jump_v0 quirk is parsed");
    check(cfg.set_keymap[0x0] && strcmp(cfg.keymap[0x0], "Q") == 0,
          "key0 binding is parsed");
    check(cfg.set_keymap[0xF] && strcmp(cfg.keymap[0xF], "Space") == 0,
          "keyF binding is parsed");

    const char *bad =
        "cycles = 0\n"
        "scale = abc\n"
        "volume = 9\n"
        "autopause = maybe\n"
        "mystery = 42\n"
        "junk line without equals\n";
    check(write_text(CONFIG_FILE, bad), "write the invalid config fixture");
    Chip8Config bad_cfg;
    memset(&bad_cfg, 0, sizeof bad_cfg);
    check(config_load(CONFIG_FILE, &bad_cfg, true),
          "invalid values do not abort the load");
    check(!bad_cfg.set_cycles && !bad_cfg.set_scale && !bad_cfg.set_volume &&
              !bad_cfg.set_autopause,
          "out-of-range and malformed values are ignored");

    Chip8Config missing;
    memset(&missing, 0, sizeof missing);
    check(config_load("tests/.build/does-not-exist.ini", &missing, false),
          "a missing optional config is not an error");
    check(!config_load("tests/.build/does-not-exist.ini", &missing, true),
          "a missing required config fails");

    char path[512];
    check(config_default_path(path, sizeof path) &&
              strstr(path, "chip8/config") != NULL,
          "default config path ends in chip8/config");

    if (failures == 0) {
        printf("all config checks passed\n");
        return 0;
    }
    printf("%d config check(s) failed\n", failures);
    return 1;
}
