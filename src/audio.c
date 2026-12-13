#include "audio.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>

#define TONE_FREQUENCY_HZ 440
#define SAMPLE_RATE 44100
#define TONE_VOLUME 0x4000 /* half scale: a square wave at full scale is harsh */

static void capture_samples(Audio *audio, const Uint8 *stream, int len)
{
    if (!audio->recording || audio->record_buffer == NULL) {
        return;
    }
    size_t samples = (size_t)len / sizeof(Sint16);
    const size_t room = audio->record_capacity - audio->record_samples;
    if (samples > room) {
        samples = room;
    }
    if (samples > 0) {
        memcpy(audio->record_buffer + audio->record_samples, stream,
               samples * sizeof(Sint16));
        audio->record_samples += samples;
    }
}

/*
 * Runs on the SDL audio thread. Plays the XO-CHIP pattern buffer when the
 * host selected it, otherwise a 440 Hz square wave, while the beeping flag
 * is set; silence and a rewound pattern otherwise.
 */
static void audio_callback(void *userdata, Uint8 *stream, int len)
{
    Audio *audio = (Audio *)userdata;
    Sint16 *out = (Sint16 *)stream;
    int sample_count = len / (int)sizeof(Sint16);
    bool beeping = SDL_AtomicGet(&audio->beeping) != 0;

    if (!beeping) {
        SDL_memset(stream, 0, (size_t)len);
        audio->phase = 0.0;            /* every beep starts on the same edge */
        audio->pattern_position = 0.0; /* offset resets when the buzzer is off */
        capture_samples(audio, stream, len);
        return;
    }

    if (audio->use_pattern) {
        /* Playback rate in samples (pattern bits) per second. */
        const double rate =
            4000.0 * pow(2.0, ((double)audio->pitch - 64.0) / 48.0);
        const double step = rate / (double)SAMPLE_RATE;
        const Sint16 amplitude =
            (Sint16)(((int)TONE_VOLUME * audio->volume) / 4);
        for (int i = 0; i < sample_count; i++) {
            int bit = (int)audio->pattern_position;
            if (bit < 0 || bit >= 128) {
                bit = 0;
                audio->pattern_position = 0.0;
            }
            int on = (audio->pattern[bit >> 3] >> (7 - (bit & 7))) & 1;
            out[i] = on ? amplitude : (Sint16)-amplitude;
            audio->pattern_position += step;
            if (audio->pattern_position >= 128.0) {
                audio->pattern_position -= 128.0;
            }
        }
        capture_samples(audio, stream, len);
        return;
    }

    const Sint16 amplitude = (Sint16)(((int)TONE_VOLUME * audio->volume) / 4);
    for (int i = 0; i < sample_count; i++) {
        out[i] = (audio->phase < 0.5) ? amplitude : (Sint16)-amplitude;
        audio->phase += (double)TONE_FREQUENCY_HZ / (double)SAMPLE_RATE;
        if (audio->phase >= 1.0) {
            audio->phase -= 1.0;
        }
    }
    capture_samples(audio, stream, len);
}

bool audio_init(Audio *audio)
{
    audio->initialized = false;
    audio->muted = false;
    audio->volume = 4;
    audio->device = 0;
    audio->phase = 0.0;
    audio->use_pattern = false;
    audio->pitch = 64;
    audio->pattern_position = 0.0;
    memset(audio->pattern, 0, sizeof audio->pattern);
    audio->recording = false;
    audio->record_buffer = NULL;
    audio->record_samples = 0;
    audio->record_capacity = 0;
    SDL_AtomicSet(&audio->beeping, 0);

    SDL_AudioSpec want;
    SDL_zero(want);
    want.freq = SAMPLE_RATE;
    want.format = AUDIO_S16SYS;
    want.channels = 1;
    want.samples = 1024;
    want.callback = audio_callback;
    want.userdata = audio;

    /* NULL with allowed_changes 0: the spec must be met exactly. */
    audio->device = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
    if (audio->device == 0) {
        fprintf(stderr, "Could not open audio device: %s (running silently)\n",
                SDL_GetError());
        return true;
    }

    SDL_PauseAudioDevice(audio->device, 0); /* start the callback */
    audio->initialized = true;
    return true;
}

void audio_set_beeping(Audio *audio, bool beeping)
{
    if (!audio->initialized) {
        return; /* no device opened (see audio_init): nothing is listening */
    }
    SDL_AtomicSet(&audio->beeping, (beeping && !audio->muted) ? 1 : 0);
}

void audio_set_pattern_mode(Audio *audio, bool enabled)
{
    if (!audio->initialized) {
        audio->use_pattern = enabled;
        return;
    }
    SDL_LockAudioDevice(audio->device);
    if (audio->use_pattern != enabled) {
        audio->use_pattern = enabled;
        audio->pattern_position = 0.0;
    }
    SDL_UnlockAudioDevice(audio->device);
}

void audio_set_pattern(Audio *audio, const uint8_t pattern[16])
{
    if (!audio->initialized) {
        memcpy(audio->pattern, pattern, sizeof audio->pattern);
        return;
    }
    SDL_LockAudioDevice(audio->device);
    memcpy(audio->pattern, pattern, sizeof audio->pattern);
    SDL_UnlockAudioDevice(audio->device);
}

void audio_set_pitch(Audio *audio, uint8_t pitch)
{
    if (!audio->initialized) {
        audio->pitch = pitch;
        return;
    }
    SDL_LockAudioDevice(audio->device);
    audio->pitch = pitch;
    SDL_UnlockAudioDevice(audio->device);
}

void audio_set_volume(Audio *audio, int volume)
{
    if (volume < 0) {
        volume = 0;
    } else if (volume > 4) {
        volume = 4;
    }
    if (!audio->initialized) {
        audio->volume = volume;
        return;
    }
    SDL_LockAudioDevice(audio->device);
    audio->volume = volume;
    SDL_UnlockAudioDevice(audio->device);
}

void audio_set_muted(Audio *audio, bool muted)
{
    audio->muted = muted;
    if (muted) {
        audio_set_beeping(audio, false);
    }
}

bool audio_start_recording(Audio *audio)
{
    if (audio->record_buffer != NULL) {
        audio->recording = true;
        return true;
    }
    /* Ten minutes at 44.1 kHz mono: about 53 MB, a sane upper bound. */
    const size_t capacity = (size_t)SAMPLE_RATE * 60u * 10u;
    audio->record_buffer = malloc(capacity * sizeof(Sint16));
    if (audio->record_buffer == NULL) {
        fprintf(stderr, "Could not allocate the audio recording buffer\n");
        return false;
    }
    audio->record_capacity = capacity;
    audio->record_samples = 0;
    audio->recording = true;
    return true;
}

static bool write_bytes(FILE *file, const void *data, size_t size)
{
    return fwrite(data, 1, size, file) == size;
}

static bool write_u16le(FILE *file, uint16_t value)
{
    uint8_t bytes[2] = {(uint8_t)(value & 0xFF), (uint8_t)(value >> 8)};
    return write_bytes(file, bytes, sizeof bytes);
}

static bool write_u32le(FILE *file, uint32_t value)
{
    uint8_t bytes[4] = {
        (uint8_t)(value & 0xFF), (uint8_t)((value >> 8) & 0xFF),
        (uint8_t)((value >> 16) & 0xFF), (uint8_t)((value >> 24) & 0xFF),
    };
    return write_bytes(file, bytes, sizeof bytes);
}

bool audio_save_recording(Audio *audio, const char *path)
{
    audio->recording = false;
    FILE *file = fopen(path, "wb");
    if (file == NULL) {
        fprintf(stderr, "Could not open WAV file '%s'\n", path);
        return false;
    }
    const uint32_t data_bytes =
        (uint32_t)(audio->record_samples * sizeof(Sint16));
    bool ok = write_bytes(file, "RIFF", 4) &&
              write_u32le(file, 36u + data_bytes) &&
              write_bytes(file, "WAVE", 4) &&
              write_bytes(file, "fmt ", 4) &&
              write_u32le(file, 16) &&        /* PCM header size */
              write_u16le(file, 1) &&         /* PCM */
              write_u16le(file, 1) &&         /* mono */
              write_u32le(file, SAMPLE_RATE) &&
              write_u32le(file, SAMPLE_RATE * 2u) && /* byte rate */
              write_u16le(file, 2) &&         /* block align */
              write_u16le(file, 16) &&        /* bits per sample */
              write_bytes(file, "data", 4) &&
              write_u32le(file, data_bytes) &&
              (data_bytes == 0 ||
               write_bytes(file, audio->record_buffer, data_bytes));
    if (fclose(file) != 0) {
        ok = false;
    }
    if (!ok) {
        fprintf(stderr, "Could not write WAV file '%s'\n", path);
    }
    return ok;
}

void audio_stop_recording(Audio *audio)
{
    audio->recording = false;
    free(audio->record_buffer);
    audio->record_buffer = NULL;
    audio->record_samples = 0;
    audio->record_capacity = 0;
}

void audio_close(Audio *audio)
{
    SDL_AtomicSet(&audio->beeping, 0);
    if (audio->device != 0) {
        SDL_CloseAudioDevice(audio->device);
        audio->device = 0;
    }
    audio_stop_recording(audio);
    audio->initialized = false;
}
