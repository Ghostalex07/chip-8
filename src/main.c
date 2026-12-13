#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <SDL.h>

#include "audio.h"
#include "chip8.h"
#include "config.h"
#include "debug.h"
#include "disasm.h"
#include "display.h"
#include "input.h"
#include "gif.h"
#include "replay.h"
#include "rewind.h"
#include "state.h"

#define VERSION "1.8.0"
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
    bool show_fps;
    const char *screenshot_path; /* BMP written when the emulator exits */
    const char *trace_path;      /* instruction trace file ("-" = stdout) */
    int bench_cycles;            /* > 0: headless benchmark, then exit */
    const char *palette_name;    /* white/green/amber/blue */
    bool autopause;              /* pause when the window loses focus */
    int volume;                  /* 0..4 audio output volume */
    bool crt;                    /* scanline overlay */
    const char *record_audio_path; /* WAV written when the emulator exits */
    const char *record_path;       /* deterministic input replay to write */
    const char *replay_path;       /* replay to play back instead of input */
    bool debug;                    /* headless terminal debugger */
    const char *record_gif_path;   /* animated GIF written on exit */
    bool help;
    bool version;
    bool no_vblank;
    bool no_mem_inc;
    bool no_logic_vf;
    bool no_shift_vy;
    bool jump_vx;
} Options;

static void default_options(Options *options)
{
    *options = (Options){
        .rom_path = NULL,
        .cycles = DEFAULT_CYCLES,
        .scale = DEFAULT_SCALE,
        .frames = 0,
        .rewind_frames = DEFAULT_REWIND,
        .schip = false,
        .xochip = false,
        .show_fps = false,
        .screenshot_path = NULL,
        .trace_path = NULL,
        .bench_cycles = 0,
        .palette_name = NULL,
        .autopause = true,
        .volume = 4,
        .crt = false,
        .record_audio_path = NULL,
        .record_path = NULL,
        .replay_path = NULL,
        .debug = false,
        .record_gif_path = NULL,
        .help = false,
        .version = false,
        .no_vblank = false,
        .no_mem_inc = false,
        .no_logic_vf = false,
        .no_shift_vy = false,
        .jump_vx = false,
    };
}

static void print_usage(FILE *out, const char *program)
{
    fprintf(out, "Usage: %s <rom_path> [options]\n", program);
    fprintf(out, "  --cycles N     instructions per frame (default %d)\n", DEFAULT_CYCLES);
    fprintf(out, "  --scale N      window pixels per lores CHIP-8 pixel, min 2 (default %d)\n", DEFAULT_SCALE);
    fprintf(out, "  --schip        enable the CHIP-48/SUPER-CHIP extensions\n");
    fprintf(out, "  --xo           enable XO-CHIP (color planes, 64 KB, pattern audio)\n");
    fprintf(out, "  --frames N     run N frames and exit (headless smoke test)\n");
    fprintf(out, "  --fps          show the measured frame rate in the title\n");
    fprintf(out, "  --screenshot P write a BMP of the final frame to P and exit\n");
    fprintf(out, "  --trace P      write an instruction trace to P (\"-\" = stdout)\n");
    fprintf(out, "  --bench N      run N cycles headless, print the speed and exit\n");
    fprintf(out, "  --palette NAME white, green, amber or blue (default white)\n");
    fprintf(out, "  --no-autopause don't pause when the window loses focus\n");
    fprintf(out, "  --config P     read defaults from P (default: ~/.config/chip8/config)\n");
    fprintf(out, "  --no-config    ignore the user config file\n");
    fprintf(out, "  --crt          draw a CRT scanline overlay\n");
    fprintf(out, "  --record-audio P write the audio output to a WAV file\n");
    fprintf(out, "  --record P     record a deterministic input replay to P\n");
    fprintf(out, "  --replay P     play back a replay file (input is ignored)\n");
    fprintf(out, "  --debug        run the headless terminal debugger\n");
    fprintf(out, "  --record-gif P write an animated GIF of the session to P\n");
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
    fprintf(out, "            F5/F9 save/load, Alt+1..9 save slot, Ctrl+1..9 load slot,\n");
    fprintf(out, "            F4 reset, Tab fast-forward, N frame step, F12 screenshot,\n");
    fprintf(out, "            F2 CRT overlay, F3 palette, -/= volume, hold Backspace rewind,\n");
    fprintf(out, "            Esc quit\n");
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
        } else if (!end_of_options && strcmp(argv[i], "--fps") == 0) {
            options->show_fps = true;
        } else if (!end_of_options && strcmp(argv[i], "--trace") == 0) {
            if (i + 1 >= argc || argv[i + 1][0] == '\0') {
                fprintf(stderr, "Missing value for --trace\n");
                return false;
            }
            i++;
            options->trace_path = argv[i];
        } else if (!end_of_options && strcmp(argv[i], "--palette") == 0) {
            if (i + 1 >= argc || argv[i + 1][0] == '\0') {
                fprintf(stderr, "Missing value for --palette\n");
                return false;
            }
            i++;
            options->palette_name = argv[i];
        } else if (!end_of_options && strcmp(argv[i], "--no-autopause") == 0) {
            options->autopause = false;
        } else if (!end_of_options && strcmp(argv[i], "--no-config") == 0) {
            /* Consumed by the pre-scan in apply_config(). */
        } else if (!end_of_options && strcmp(argv[i], "--config") == 0) {
            if (i + 1 >= argc || argv[i + 1][0] == '\0') {
                fprintf(stderr, "Missing value for --config\n");
                return false;
            }
            i++; /* already loaded by apply_config() */
        } else if (!end_of_options && strcmp(argv[i], "--crt") == 0) {
            options->crt = true;
        } else if (!end_of_options && strcmp(argv[i], "--record-audio") == 0) {
            if (i + 1 >= argc || argv[i + 1][0] == '\0') {
                fprintf(stderr, "Missing value for --record-audio\n");
                return false;
            }
            i++;
            options->record_audio_path = argv[i];
        } else if (!end_of_options && strcmp(argv[i], "--record") == 0) {
            if (i + 1 >= argc || argv[i + 1][0] == '\0') {
                fprintf(stderr, "Missing value for --record\n");
                return false;
            }
            i++;
            options->record_path = argv[i];
        } else if (!end_of_options && strcmp(argv[i], "--replay") == 0) {
            if (i + 1 >= argc || argv[i + 1][0] == '\0') {
                fprintf(stderr, "Missing value for --replay\n");
                return false;
            }
            i++;
            options->replay_path = argv[i];
        } else if (!end_of_options && strcmp(argv[i], "--debug") == 0) {
            options->debug = true;
        } else if (!end_of_options && strcmp(argv[i], "--record-gif") == 0) {
            if (i + 1 >= argc || argv[i + 1][0] == '\0') {
                fprintf(stderr, "Missing value for --record-gif\n");
                return false;
            }
            i++;
            options->record_gif_path = argv[i];
        } else if (!end_of_options && strcmp(argv[i], "--bench") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Missing value for --bench\n");
                return false;
            }
            i++;
            if (!parse_positive_int("--bench", argv[i], 1, INT_MAX,
                                    &options->bench_cycles)) {
                return false;
            }
        } else if (!end_of_options && strcmp(argv[i], "--screenshot") == 0) {
            if (i + 1 >= argc || argv[i + 1][0] == '\0') {
                fprintf(stderr, "Missing value for --screenshot\n");
                return false;
            }
            i++;
            options->screenshot_path = argv[i];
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

/* Loads the user config (unless --no-config) before the CLI is parsed, so
 * command-line flags override it. An explicit --config file must exist; the
 * default ~/.config/chip8/config is optional. */
static bool apply_config(int argc, char **argv, Options *options,
                         Chip8Config *config)
{
    memset(config, 0, sizeof(*config));

    const char *path = NULL;
    bool required = false;
    bool disabled = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--") == 0) {
            break;
        }
        if (strcmp(argv[i], "--no-config") == 0) {
            disabled = true;
        } else if (strcmp(argv[i], "--config") == 0 && i + 1 < argc) {
            path = argv[++i];
            required = true;
        }
    }
    if (disabled) {
        return true;
    }
    char default_path[512];
    if (path == NULL) {
        if (!config_default_path(default_path, sizeof default_path)) {
            return true;
        }
        path = default_path;
    }
    if (!config_load(path, config, required)) {
        return false;
    }

    if (config->set_cycles) {
        options->cycles = config->cycles;
    }
    if (config->set_scale) {
        options->scale = config->scale;
    }
    if (config->set_palette) {
        options->palette_name = config->palette;
    }
    if (config->set_volume) {
        options->volume = config->volume;
    }
    if (config->set_autopause) {
        options->autopause = config->autopause;
    }
    if (config->set_fps) {
        options->show_fps = config->show_fps;
    }
    if (config->set_schip && config->schip) {
        options->schip = true;
    }
    if (config->set_xochip && config->xochip) {
        options->xochip = true;
        options->schip = true;
    }
    if (config->set_rewind) {
        options->rewind_frames = config->rewind_frames;
    }
    if (config->set_vblank) {
        options->no_vblank = !config->vblank;
    }
    if (config->set_mem_inc) {
        options->no_mem_inc = !config->mem_inc;
    }
    if (config->set_logic_vf) {
        options->no_logic_vf = !config->logic_vf;
    }
    if (config->set_shift_vy) {
        options->no_shift_vy = !config->shift_vy;
    }
    if (config->set_jump_v0) {
        options->jump_vx = !config->jump_v0;
    }
    return true;
}

static void apply_keymap(Input *input, const Chip8Config *config)
{
    static const char hex[] = "0123456789ABCDEF";
    for (int key = 0; key < CHIP8_KEY_COUNT; key++) {
        if (!config->set_keymap[key]) {
            continue;
        }
        if (!input_set_binding(input, key, config->keymap[key])) {
            fprintf(stderr, "config: unknown scancode '%s' for key%c\n",
                    config->keymap[key], hex[key]);
        }
    }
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

/* Initializes the machine and applies the selected extension profile and
 * explicit quirk overrides. Used at startup and by F4 (reset). */
static void stop_recording(Replay *recording, bool *active, const char *reason)
{
    if (!*active) {
        return;
    }
    fprintf(stderr, "Stopped recording: %s\n", reason);
    replay_free(recording);
    *active = false;
}

static void configure_machine(Chip8 *chip8, const Options *options)
{
    chip8_init(chip8);
    if (options->xochip) {
        chip8_enable_xochip(chip8);
    } else if (options->schip) {
        chip8_enable_schip(chip8);
    }
    if (options->no_vblank) {
        chip8->quirks.display_waits_for_vblank = false;
    }
    if (options->no_mem_inc) {
        chip8->quirks.memory_increments_i = false;
    }
    if (options->no_logic_vf) {
        chip8->quirks.logic_resets_vf = false;
    }
    if (options->no_shift_vy) {
        chip8->quirks.shift_copies_vy = false;
    }
    if (options->jump_vx) {
        chip8->quirks.jump_uses_v0 = false;
    }
}

/* "screenshot-YYYYMMDD-HHMMSS.bmp" in the current directory. */
static void screenshot_name(char *buffer, size_t size)
{
    const time_t now = time(NULL);
    const struct tm *local = localtime(&now);
    if (local == NULL || strftime(buffer, size, "screenshot-%Y%m%d-%H%M%S.bmp",
                                 local) == 0) {
        snprintf(buffer, size, "screenshot.bmp");
    }
}

int main(int argc, char **argv)
{
    /* The CHIP-8 core does not depend on SDL: it can be initialized and
     * tested on its own. It is initialized first so the quirk flags can
     * override the COSMAC VIP defaults. */
    Chip8 chip8;
    chip8_init(&chip8);

    Options options;
    Chip8Config config;
    default_options(&options);
    if (!apply_config(argc, argv, &options, &config)) {
        return EXIT_FAILURE;
    }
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

    if (options.record_path != NULL && options.replay_path != NULL) {
        fprintf(stderr, "--record and --replay cannot be used together\n");
        return EXIT_FAILURE;
    }

    /* A replay carries the mode and quirks it was recorded with; loading it
     * before configure_machine() makes the machine match the recording. */
    Replay replay;
    memset(&replay, 0, sizeof replay);
    const bool replay_mode = options.replay_path != NULL;
    if (replay_mode) {
        if (!replay_load(&replay, options.replay_path)) {
            return EXIT_FAILURE;
        }
        options.schip = replay.schip;
        options.xochip = replay.xochip;
        options.no_vblank = !replay.display_waits_for_vblank;
        options.no_mem_inc = !replay.memory_increments_i;
        options.no_logic_vf = !replay.logic_resets_vf;
        options.no_shift_vy = !replay.shift_copies_vy;
        options.jump_vx = !replay.jump_uses_v0;
        options.frames = 0;
    }

    /* Install the SCHIP/XO-CHIP profile and the user's explicit quirk flags
     * (order-independent: the profile first, the flags on top). */
    configure_machine(&chip8, &options);

    if (!chip8_load_rom(&chip8, options.rom_path)) {
        return EXIT_FAILURE;
    }

    if (replay_mode) {
        if (!replay_matches_rom(&replay, options.rom_path)) {
            replay_free(&replay);
            return EXIT_FAILURE;
        }
        chip8.rng_state = replay.rng_state;
    }

    if (options.debug) {
        int result = chip8_debug_repl(&chip8, options.rom_path);
        replay_free(&replay);
        return result == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    Replay recording;
    memset(&recording, 0, sizeof recording);
    bool recording_active = false;
    if (!replay_mode && options.record_path != NULL) {
        if (!replay_start(&recording, &chip8, options.rom_path)) {
            replay_free(&replay);
            return EXIT_FAILURE;
        }
        recording_active = true;
    }

    if (options.palette_name != NULL &&
        display_palette_find(options.palette_name) < 0) {
        fprintf(stderr, "Unknown palette '%s' (available:", options.palette_name);
        for (int k = 0; k < display_palette_count(); k++) {
            fprintf(stderr, " %s", display_palette_name(k));
        }
        fprintf(stderr, ")\n");
        return EXIT_FAILURE;
    }

    if (options.bench_cycles > 0) {
        const Uint64 start = SDL_GetPerformanceCounter();
        for (int i = 0; i < options.bench_cycles; i++) {
            chip8_cycle(&chip8);
            if (i % options.cycles == options.cycles - 1) {
                chip8_frame_end(&chip8);
                chip8_tick_timers(&chip8);
            }
        }
        const Uint64 end = SDL_GetPerformanceCounter();
        const double seconds = (double)(end - start) /
                               (double)SDL_GetPerformanceFrequency();
        const double mhz = seconds > 0.0
                               ? (double)options.bench_cycles / seconds / 1e6
                               : 0.0;
        printf("bench: %d cycles in %.3f s (%.2f MHz)\n",
               options.bench_cycles, seconds, mhz);
        return EXIT_SUCCESS;
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "Could not initialize SDL: %s\n", SDL_GetError());
        return EXIT_FAILURE;
    }

    Display display;
    if (!display_init(&display, options.scale)) {
        SDL_Quit();
        return EXIT_FAILURE;
    }
    int palette_index = 0;
    if (options.palette_name != NULL) {
        palette_index = display_palette_find(options.palette_name);
        display_set_palette(&display, palette_index);
    }

    FILE *trace = NULL;
    if (options.trace_path != NULL) {
        trace = strcmp(options.trace_path, "-") == 0
                    ? stdout
                    : fopen(options.trace_path, "w");
        if (trace == NULL) {
            fprintf(stderr, "Could not open trace file '%s'\n", options.trace_path);
            display_destroy(&display);
            SDL_Quit();
            return EXIT_FAILURE;
        }
    }

    Input input;
    input_init(&input);
    apply_keymap(&input, &config);

    /* Headless video drivers never own focus: their synthetic gain/loss
     * events must not pause automated runs (--frames, --screenshot). */
    const char *video_driver = SDL_GetCurrentVideoDriver();
    const bool autopause_supported =
        video_driver != NULL && strcmp(video_driver, "dummy") != 0 &&
        strcmp(video_driver, "offscreen") != 0;

    /* Audio is optional: audio_init() only warns and leaves the emulator
     * running silently when no device is available. */
    Audio audio;
    audio_init(&audio);
    audio_set_volume(&audio, options.volume);
    audio_set_pattern_mode(&audio, options.xochip);
    if (options.record_audio_path != NULL) {
        audio_start_recording(&audio);
    }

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
    const size_t slot_path_size = strlen(options.rom_path) + sizeof ".state.9";
    char *slot_path = malloc(slot_path_size);
    Rewind rewind;
    if (!rewind_init(&rewind, options.rewind_frames)) {
        fprintf(stderr, "Could not allocate the rewind buffer; "
                        "rewind disabled\n");
        rewind_init(&rewind, 0);
    }

    GifRecorder gif;
    bool gif_active = false;
    if (options.record_gif_path != NULL) {
        uint32_t colors[4];
        display_palette_rgb(&display, colors);
        if (!gif_start(&gif, options.record_gif_path, colors, 2)) {
            fprintf(stderr, "Could not open GIF file '%s'\n",
                    options.record_gif_path);
            return EXIT_FAILURE;
        }
        gif_active = true;
    }

    bool paused = false;
    bool muted = false;
    int volume = options.volume;
    bool crt = options.crt;
    display_set_crt(&display, crt);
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
    Uint64 fps_window_start = SDL_GetPerformanceCounter();
    int fps_window_frames = 0;
    double measured_fps = 0.0;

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
        if (options.autopause && !replay_mode && autopause_supported &&
            input.focus_lost && !paused) {
            paused = true;
            set_status(status, sizeof status, &status_frames, "autopause");
        }
        input.focus_lost = false;
        if (input.cycle_palette) {
            input.cycle_palette = false;
            palette_index = (palette_index + 1) % display_palette_count();
            display_set_palette(&display, palette_index);
            char message[32];
            snprintf(message, sizeof message, "palette: %s",
                     display_palette_name(palette_index));
            set_status(status, sizeof status, &status_frames, message);
        }
        if (input.toggle_crt) {
            input.toggle_crt = false;
            crt = !crt;
            display_set_crt(&display, crt);
            set_status(status, sizeof status, &status_frames,
                       crt ? "crt on" : "crt off");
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
        if (input.volume_up || input.volume_down) {
            if (input.volume_up && volume < 4) {
                volume++;
            } else if (input.volume_down && volume > 0) {
                volume--;
            }
            input.volume_up = false;
            input.volume_down = false;
            audio_set_volume(&audio, volume);
            char message[16];
            snprintf(message, sizeof message, "volume %d/4", volume);
            set_status(status, sizeof status, &status_frames, message);
        }
        if (input.reset) {
            input.reset = false;
            stop_recording(&recording, &recording_active, "reset");
            configure_machine(&chip8, &options);
            if (chip8_load_rom(&chip8, options.rom_path)) {
                rewind_clear(&rewind);
                set_status(status, sizeof status, &status_frames, "reset");
            } else {
                set_status(status, sizeof status, &status_frames, "reset failed");
            }
        }
        if (input.screenshot) {
            input.screenshot = false;
            char name[64];
            screenshot_name(name, sizeof name);
            set_status(status, sizeof status, &status_frames,
                       display_save_bmp(&display, chip8.display, name) ? "screenshot saved"
                                                            : "screenshot failed");
        }
        if (input.save_slot != 0) {
            const int slot = input.save_slot;
            input.save_slot = 0;
            if (slot_path != NULL) {
                snprintf(slot_path, slot_path_size, "%s.state.%d",
                         options.rom_path, slot);
            }
            if (slot_path != NULL &&
                chip8_save_state(&chip8, slot_path)) {
                char message[24];
                snprintf(message, sizeof message, "slot %d saved", slot);
                set_status(status, sizeof status, &status_frames, message);
            } else {
                set_status(status, sizeof status, &status_frames, "save failed");
            }
        }
        if (input.load_slot != 0) {
            const int slot = input.load_slot;
            input.load_slot = 0;
            stop_recording(&recording, &recording_active, "state loaded");
            if (slot_path != NULL) {
                snprintf(slot_path, slot_path_size, "%s.state.%d",
                         options.rom_path, slot);
            }
            if (slot_path != NULL &&
                chip8_load_state(&chip8, slot_path)) {
                rewind_clear(&rewind);
                char message[24];
                snprintf(message, sizeof message, "slot %d loaded", slot);
                set_status(status, sizeof status, &status_frames, message);
            } else {
                set_status(status, sizeof status, &status_frames, "load failed");
            }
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
            stop_recording(&recording, &recording_active, "state loaded");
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

        if (!replay_mode && input.rewind_held && recording_active) {
            stop_recording(&recording, &recording_active, "rewind");
        }
        const bool rewinding = !replay_mode && input.rewind_held;
        const bool stepping = paused && input.step_frame;
        input.step_frame = false;
        if (rewinding) {
            /* At the oldest snapshot the machine stays frozen (the pop is a
             * no-op) instead of alternating between running and rewinding. */
            rewind_pop(&rewind, &chip8);
        }

        /* Playback owns the keypad and the per-frame cycle budget; recording
         * stores both, so playback reproduces the same emulated timeline. */
        int frame_cycles = input.fast_forward_held
                               ? options.cycles * 8
                               : options.cycles;
        if (replay_mode) {
            if (replay.cursor >= replay.count) {
                break;
            }
            const ReplayFrame *frame = &replay.frames[replay.cursor++];
            for (int k = 0; k < CHIP8_KEY_COUNT; k++) {
                chip8.keys[k] = ((frame->keys >> k) & 1u) != 0;
            }
            unsigned recorded_cycles = frame->cycles;
            if (recorded_cycles < 1 || recorded_cycles > 1000000u) {
                recorded_cycles = (unsigned)options.cycles;
            }
            frame_cycles = (int)recorded_cycles;
        } else {
            memcpy(chip8.keys, input.keys, sizeof(chip8.keys));
        }

        if ((!paused && !rewinding) || stepping) {
            const int cycles = frame_cycles;
            for (int i = 0; i < cycles; i++) {
                if (trace != NULL) {
                    char line[128];
                    chip8_disassemble(&chip8, chip8.pc, line, sizeof line);
                    fprintf(trace, "%04X  %s\n", (unsigned)chip8.pc, line);
                }
                chip8_cycle(&chip8);
            }
            chip8_tick_timers(&chip8);
            if (recording_active &&
                !replay_record_frame(&recording, &chip8, (unsigned)cycles)) {
                stop_recording(&recording, &recording_active,
                               "out of memory");
            }
        }

        audio_set_pattern_mode(&audio, chip8.xochip);
        if (chip8.xochip) {
            audio_set_pattern(&audio, chip8.audio_pattern);
            audio_set_pitch(&audio, chip8.audio_pitch);
        }
        audio_set_beeping(&audio,
                          !paused && !rewinding && chip8.sound_timer > 0);
        display_render(&display, chip8.display);
        if (gif_active && !paused && !rewinding) {
            gif_add_frame(&gif, chip8.display);
        }

        format_title(title, sizeof title, rom_name, &chip8, paused, muted,
                     rewinding, status);
        if (input.fast_forward_held) {
            strncat(title, " | fast-forward", sizeof title - strlen(title) - 1);
        }
        if (options.show_fps) {
            char rate[32];
            snprintf(rate, sizeof rate, " | %.1f fps", measured_fps);
            strncat(title, rate, sizeof title - strlen(title) - 1);
        }
        if (strcmp(title, shown_title) != 0) {
            display_set_title(&display, title);
            snprintf(shown_title, sizeof shown_title, "%s", title);
        }

        if ((!paused && !rewinding) || stepping) {
            chip8_frame_end(&chip8); /* releases a CPU waiting for v-blank */
            rewind_push(&rewind, &chip8);
        }

        if (replay_mode && replay.cursor >= replay.count) {
            break; /* the recording ended: stop on its last rendered frame */
        }

        frames++;
        fps_window_frames++;
        if (now - fps_window_start >= performance_frequency) {
            measured_fps = (double)fps_window_frames * (double)performance_frequency /
                           (double)(now - fps_window_start);
            fps_window_frames = 0;
            fps_window_start = now;
        }
        if (options.frames > 0 && frames >= options.frames) {
            break;
        }
        if (delay_credit >= 1.0) {
            SDL_Delay((Uint32)delay_credit);
        }
    }

    bool exit_ok = true;
    if (options.screenshot_path != NULL) {
        exit_ok = display_save_bmp(&display, chip8.display, options.screenshot_path);
    }
    if (trace != NULL && trace != stdout) {
        fclose(trace);
    } else if (trace == stdout) {
        fflush(stdout);
    }
    if (options.record_audio_path != NULL &&
        !audio_save_recording(&audio, options.record_audio_path)) {
        exit_ok = false;
    }
    if (recording_active) {
        if (!replay_save(&recording, options.record_path)) {
            exit_ok = false;
        }
        replay_free(&recording);
    }
    replay_free(&replay);
    if (gif_active && !gif_finish(&gif)) {
        exit_ok = false;
    }
    input_close(&input);
    audio_close(&audio);
    display_destroy(&display);
    rewind_close(&rewind);
    free(state_path);
    free(slot_path);
    SDL_Quit();
    return exit_ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
