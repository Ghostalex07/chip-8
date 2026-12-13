#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>

#include "audio.h"
#include "chip8.h"
#include "display.h"
#include "input.h"
#include "rewind.h"
#include "state.h"

#define VERSION "1.3.0"
#define DEFAULT_CYCLES 10     /* instructions per frame → ~600 Hz */
#define DEFAULT_SCALE 10      /* 640×320 window */
#define DEFAULT_REWIND 600    /* frames of history (10 s at 60 fps) */
#define MAX_REWIND 3600       /* 60 s; the buffer is capacity × Chip8 */
#define TARGET_FPS 60
#define TARGET_FRAME_MS (1000.0 / TARGET_FPS)

typedef struct {
    const char *rom_path;
    int cycles;
    int scale;
    int frames; /* 0 = run until the user quits */
    int rewind_frames; /* snapshot history; 0 disables rewind */
    bool schip;
    bool xochip;
    bool help;
    bool version;
    bool no_vblank;
    bool no_mem_inc;
    bool no_logic_vf;
    bool no_shift_vy;
    bool jump_vx;
} Options;

static void print_usage(FILE *out, const char *program)
{
    fprintf(out, "Usage: %s <rom_path> [options]\n", program);
    fprintf(out, "  --cycles N     instructions per frame (default %d)\n", DEFAULT_CYCLES);
    fprintf(out, "  --scale N      window pixels per lores CHIP-8 pixel, min 2 (default %d)\n", DEFAULT_SCALE);
    fprintf(out, "  --schip        enable the CHIP-48/SUPER-CHIP extensions\n");
    fprintf(out, "  --xo           enable XO-CHIP (color planes, 64 KB, pattern audio)\n");
    fprintf(out, "  --frames N     run N frames and exit (headless smoke test)\n");
    fprintf(out, "  --rewind N     frames of rewind history, 0 disables (default %d)\n", DEFAULT_REWIND);
    fprintf(out, "  --help         show this help and exit\n");
    fprintf(out, "  --version      show the version and exit\n");
    fprintf(out, "  Quirk flags (CHIP-8 default = original COSMAC VIP):\n");
    fprintf(out, "    --no-vblank    sprites don't wait for vertical blanking\n");
    fprintf(out, "    --no-mem-inc   FX55/FX65 don't increment I\n");
    fprintf(out, "    --no-logic-vf  OR/AND/XOR don't reset VF\n");
    fprintf(out, "    --no-shift-vy  8XY6/8XYE shift VX in place instead of copying VY\n");
    fprintf(out, "    --jump-vx      BNNN jumps to NNN+VX instead of NNN+V0\n");
    fprintf(out, "  Controls: F11 or Alt+Enter fullscreen, Space pause, M mute,\n");
    fprintf(out, "            F5 save state, F9 load state, hold Backspace rewind, Esc quit\n");
}

static bool parse_positive_int(const char *flag, const char *text, int min, int max, int *out)
{
    char *end;
    long value = strtol(text, &end, 10);
    if (end == text || *end != '\0' || value < min || value > max) {
        fprintf(stderr, "Invalid value for %s: '%s'\n", flag, text);
        return false;
    }
    *out = (int)value;
    return true;
}

static bool parse_arguments(int argc, char **argv, Options *options)
{
    *options = (Options){
        .rom_path = NULL,
        .cycles = DEFAULT_CYCLES,
        .scale = DEFAULT_SCALE,
        .frames = 0,
        .rewind_frames = DEFAULT_REWIND,
        .schip = false,
        .xochip = false,
        .help = false,
        .version = false,
        .no_vblank = false,
        .no_mem_inc = false,
        .no_logic_vf = false,
        .no_shift_vy = false,
        .jump_vx = false,
    };

    /* --help/--version win over everything else, even a later bad flag,
     * but a "--" still ends the options (the parser below agrees). */
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--") == 0) {
            break;
        }
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            options->help = true;
            return true;
        }
        if (strcmp(argv[i], "--version") == 0) {
            options->version = true;
            return true;
        }
    }

    bool end_of_options = false;
    for (int i = 1; i < argc; i++) {
        if (!end_of_options && strcmp(argv[i], "--") == 0) {
            end_of_options = true;
            continue;
        }
        if (!end_of_options && strcmp(argv[i], "--schip") == 0) {
            options->schip = true;
        } else if (!end_of_options && strcmp(argv[i], "--xo") == 0) {
            options->xochip = true;
            options->schip = true;
        } else if (!end_of_options && strcmp(argv[i], "--cycles") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Missing value for --cycles\n");
                return false;
            }
            i++;
            if (!parse_positive_int("--cycles", argv[i], 1, 100000, &options->cycles)) {
                return false;
            }
        } else if (!end_of_options && strcmp(argv[i], "--scale") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Missing value for --scale\n");
                return false;
            }
            i++;
            /* The renderer's logical surface is the physical 128x64, so a
             * lores pixel needs at least 2 window pixels to be visible. */
            if (!parse_positive_int("--scale", argv[i], 2,
                                    INT_MAX / CHIP8_DISPLAY_WIDTH, &options->scale)) {
                return false;
            }
        } else if (!end_of_options && strcmp(argv[i], "--frames") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Missing value for --frames\n");
                return false;
            }
            i++;
            if (!parse_positive_int("--frames", argv[i], 1, INT_MAX, &options->frames)) {
                return false;
            }
        } else if (!end_of_options && strcmp(argv[i], "--rewind") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Missing value for --rewind\n");
                return false;
            }
            i++;
            if (!parse_positive_int("--rewind", argv[i], 0, MAX_REWIND,
                                    &options->rewind_frames)) {
                return false;
            }
        } else if (!end_of_options && strcmp(argv[i], "--no-vblank") == 0) {
            options->no_vblank = true;
        } else if (!end_of_options && strcmp(argv[i], "--no-mem-inc") == 0) {
            options->no_mem_inc = true;
        } else if (!end_of_options && strcmp(argv[i], "--no-logic-vf") == 0) {
            options->no_logic_vf = true;
        } else if (!end_of_options && strcmp(argv[i], "--no-shift-vy") == 0) {
            options->no_shift_vy = true;
        } else if (!end_of_options && strcmp(argv[i], "--jump-vx") == 0) {
            options->jump_vx = true;
        } else if (!end_of_options && argv[i][0] == '-') {
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            return false;
        } else if (options->rom_path == NULL) {
            options->rom_path = argv[i];
        } else {
            fprintf(stderr, "Unexpected argument: %s\n", argv[i]);
            return false;
        }
    }

    if (!options->help && !options->version && options->rom_path == NULL) {
        fprintf(stderr, "Missing ROM path\n");
        return false;
    }
    return true;
}

/* Builds the window title, e.g. "chip8 | catch.ch8 | 64x32 | paused". */
static void format_title(char *buffer, size_t size, const char *rom_name,
                         const Chip8 *chip8, bool paused, bool muted,
                         bool rewinding, const char *status)
{
    snprintf(buffer, size, "chip8 | %s | %s%s%s%s%s%s",
             rom_name,
             chip8->hires ? "128x64" : "64x32",
             paused ? " | paused" : "",
             muted ? " | muted" : "",
             rewinding ? " | rewinding" : "",
             status[0] != '\0' ? " | " : "", status);
}

/* Shows a short message in the title for about two seconds. */
static void set_status(char *status, size_t size, int *frames, const char *text)
{
    snprintf(status, size, "%s", text);
    *frames = 2 * TARGET_FPS;
}

int main(int argc, char **argv)
{
    /* The CHIP-8 core does not depend on SDL: it can be initialized and
     * tested on its own. It is initialized first so the quirk flags can
     * override the COSMAC VIP defaults. */
    Chip8 chip8;
    chip8_init(&chip8);

    Options options;
    if (!parse_arguments(argc, argv, &options)) {
        print_usage(stderr, argv[0]);
        return EXIT_FAILURE;
    }
    if (options.help) {
        print_usage(stdout, argv[0]);
        return EXIT_SUCCESS;
    }
    if (options.version) {
        printf("chip8 %s\n", VERSION);
        return EXIT_SUCCESS;
    }

    /* Install the SCHIP/XO-CHIP profile first, then apply the user's explicit
     * quirk flags on top, so --schip --no-vblank and the reverse order agree. */
    if (options.xochip) {
        chip8_enable_xochip(&chip8);
    } else if (options.schip) {
        chip8_enable_schip(&chip8);
    }
    if (options.no_vblank) {
        chip8.quirks.display_waits_for_vblank = false;
    }
    if (options.no_mem_inc) {
        chip8.quirks.memory_increments_i = false;
    }
    if (options.no_logic_vf) {
        chip8.quirks.logic_resets_vf = false;
    }
    if (options.no_shift_vy) {
        chip8.quirks.shift_copies_vy = false;
    }
    if (options.jump_vx) {
        chip8.quirks.jump_uses_v0 = false;
    }

    if (!chip8_load_rom(&chip8, options.rom_path)) {
        return EXIT_FAILURE;
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "Could not initialize SDL: %s\n", SDL_GetError());
        return EXIT_FAILURE;
    }

    Display display;
    if (!display_init(&display, options.scale)) {
        SDL_Quit();
        return EXIT_FAILURE;
    }

    Input input;
    input_init(&input);

    /* Audio is optional: audio_init() only warns and leaves the emulator
     * running silently when no device is available. */
    Audio audio;
    audio_init(&audio);
    audio_set_pattern_mode(&audio, options.xochip);

    const char *rom_name = strrchr(options.rom_path, '/');
    const char *backslash = strrchr(options.rom_path, '\\');
    if (backslash != NULL && (rom_name == NULL || backslash > rom_name)) {
        rom_name = backslash;
    }
    rom_name = (rom_name != NULL) ? rom_name + 1 : options.rom_path;

    /* Save states and rewind are host features: the core only knows how to
     * serialize itself and how to copy a snapshot. */
    const size_t state_path_size = strlen(options.rom_path) + sizeof ".state";
    char *state_path = malloc(state_path_size);
    if (state_path != NULL) {
        snprintf(state_path, state_path_size, "%s.state", options.rom_path);
    } else {
        fprintf(stderr, "Could not allocate the save-state path; "
                        "save states disabled\n");
    }
    Rewind rewind;
    if (!rewind_init(&rewind, options.rewind_frames)) {
        fprintf(stderr, "Could not allocate the rewind buffer; "
                        "rewind disabled\n");
        rewind_init(&rewind, 0);
    }

    bool paused = false;
    bool muted = false;
    char status[32] = "";
    int status_frames = 0;
    char title[256] = "";
    char shown_title[256] = "";
    format_title(title, sizeof title, rom_name, &chip8, paused, muted,
                 false, status);
    display_set_title(&display, title);
    snprintf(shown_title, sizeof shown_title, "%s", title);

    const Uint64 performance_frequency = SDL_GetPerformanceFrequency();
    double delay_credit = 0.0; /* sleep milliseconds owed to the pacer */
    Uint64 previous_frame = 0;
    bool have_previous_frame = false;
    int frames = 0;

    while (!input.quit && !chip8.exit_requested) {
        /* Fixed 60 FPS pace: the timers and the emulated CPU speed depend
         * on this loop. The sleep budget is accumulated as an error term
         * instead of truncating a fractional millisecond every frame, so
         * the loop runs at exactly 60 Hz (the old way averaged ~60.7). */
        const Uint64 now = SDL_GetPerformanceCounter();
        if (have_previous_frame) {
            const double period_ms =
                (double)(now - previous_frame) * 1000.0 /
                (double)performance_frequency;
            delay_credit += TARGET_FRAME_MS - period_ms;
            if (delay_credit > 4.0 * TARGET_FRAME_MS) {
                delay_credit = 4.0 * TARGET_FRAME_MS; /* anti-spiral guard */
            } else if (delay_credit < -TARGET_FRAME_MS) {
                delay_credit = 0.0;
            }
        }
        previous_frame = now;
        have_previous_frame = true;

        input_poll(&input);
        if (input.quit) {
            break;
        }
        if (input.toggle_fullscreen) {
            display_toggle_fullscreen(&display);
            input.toggle_fullscreen = false;
        }
        if (input.toggle_pause) {
            paused = !paused;
            input.toggle_pause = false;
        }
        if (input.toggle_mute) {
            muted = !muted;
            audio_set_muted(&audio, muted);
            input.toggle_mute = false;
        }
        if (input.save_state) {
            input.save_state = false;
            if (state_path != NULL && chip8_save_state(&chip8, state_path)) {
                set_status(status, sizeof status, &status_frames, "state saved");
            } else {
                set_status(status, sizeof status, &status_frames, "save failed");
            }
        }
        if (input.load_state) {
            input.load_state = false;
            if (state_path != NULL && chip8_load_state(&chip8, state_path)) {
                /* The old timeline no longer leads here. */
                rewind_clear(&rewind);
                set_status(status, sizeof status, &status_frames, "state loaded");
            } else {
                set_status(status, sizeof status, &status_frames, "load failed");
            }
        }
        if (status_frames > 0 && --status_frames == 0) {
            status[0] = '\0';
        }

        const bool rewinding = input.rewind_held;
        if (rewinding) {
            /* At the oldest snapshot the machine stays frozen (the pop is a
             * no-op) instead of alternating between running and rewinding. */
            rewind_pop(&rewind, &chip8);
        }
        memcpy(chip8.keys, input.keys, sizeof(chip8.keys));

        if (!paused && !rewinding) {
            for (int i = 0; i < options.cycles; i++) {
                chip8_cycle(&chip8);
            }
            chip8_tick_timers(&chip8);
        }

        audio_set_pattern_mode(&audio, chip8.xochip);
        if (chip8.xochip) {
            audio_set_pattern(&audio, chip8.audio_pattern);
            audio_set_pitch(&audio, chip8.audio_pitch);
        }
        audio_set_beeping(&audio,
                          !paused && !rewinding && chip8.sound_timer > 0);
        display_render(&display, chip8.display);

        format_title(title, sizeof title, rom_name, &chip8, paused, muted,
                     rewinding, status);
        if (strcmp(title, shown_title) != 0) {
            display_set_title(&display, title);
            snprintf(shown_title, sizeof shown_title, "%s", title);
        }

        if (!paused && !rewinding) {
            chip8_frame_end(&chip8); /* releases a CPU waiting for v-blank */
            rewind_push(&rewind, &chip8);
        }

        frames++;
        if (options.frames > 0 && frames >= options.frames) {
            break;
        }
        if (delay_credit >= 1.0) {
            SDL_Delay((Uint32)delay_credit);
        }
    }

    audio_close(&audio);
    display_destroy(&display);
    rewind_close(&rewind);
    free(state_path);
    SDL_Quit();
    return EXIT_SUCCESS;
}
