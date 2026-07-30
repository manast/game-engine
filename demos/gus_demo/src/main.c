/*
 * Native Gravis Ultrasound MOD playback demo.
 *
 * Forces the GF1 backend, loads a ProTracker module, and services tracker
 * ticks in the foreground while the GF1 mixes samples in hardware.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <bios.h>

#include <retro/gus.h>
#include <retro/keyboard.h>
#include <retro/mod_player.h>

#define DEFAULT_MOD_FILE "ASSETS\\STARDSTM.MOD"
#define FALLBACK_MOD_FILE "ASSETS\\MODTEST.MOD"
#define AUTO_ROW_CHANGES 24
#define STATUS_ROW_INTERVAL 4

static int arg_equals(const char *left, const char *right)
{
    while (*left && *right) {
        char left_char = *left++;
        char right_char = *right++;

        if (left_char >= 'A' && left_char <= 'Z') left_char += 'a' - 'A';
        if (right_char >= 'A' && right_char <= 'Z') right_char += 'a' - 'A';
        if (left_char != right_char) return 0;
    }
    return *left == '\0' && *right == '\0';
}

static const char *mod_error_name(mod_error_t error)
{
    switch (error) {
        case MOD_OK:                    return "OK";
        case MOD_ERR_NO_SOUNDCARD:      return "GUS not found";
        case MOD_ERR_FILE_NOT_FOUND:    return "file not found";
        case MOD_ERR_INVALID_FORMAT:    return "invalid MOD format";
        case MOD_ERR_OUT_OF_MEMORY:     return "not enough memory";
        case MOD_ERR_ALREADY_PLAYING:   return "already playing";
        case MOD_ERR_NOT_LOADED:        return "no MOD loaded";
        case MOD_ERR_DMA_ALLOC:         return "DMA allocation failed";
        case MOD_ERR_UNSUPPORTED:       return "unsupported operation";
    }
    return "unknown error";
}

static void draw_meter(uint8_t volume)
{
    uint8_t filled = (uint8_t)(volume >> 3);
    uint8_t index;

    putchar('[');
    for (index = 0; index < 8; index++) {
        putchar(index < filled ? '#' : '.');
    }
    putchar(']');
}

static uint32_t bios_ticks(void)
{
    long ticks = 0;

    _bios_timeofday(_TIME_GETCLOCK, &ticks);
    return (uint32_t)ticks;
}

static void print_usage(void)
{
    printf("Usage: gusdemo [filename.mod] [-auto] [-quiet]\n");
    printf("Default: %s (fallback: %s)\n\n",
           DEFAULT_MOD_FILE, FALLBACK_MOD_FILE);
    printf("  -auto   Play 24 row changes, then return DOS errorlevel\n\n");
    printf("  -quiet  Suppress periodic status output\n\n");
    printf("Controls:\n");
    printf("  ESC     Quit\n");
    printf("  R       Restart song\n");
    printf("  +/-     Volume up / down\n");
}

int main(int argc, char *argv[])
{
    const char *filename = DEFAULT_MOD_FILE;
    const char *ultrasnd;
    mod_config_t config;
    mod_song_info_t song;
    mod_error_t error;
    uint8_t last_position = 0xFF;
    uint8_t last_row = 0xFF;
    uint8_t volume = 64;
    uint8_t automatic = 0;
    uint8_t quiet = 0;
    uint8_t filename_set = 0;
    uint16_t row_changes = 0;
    uint16_t overruns;
    uint8_t peak_pending;
    uint32_t playback_started;
    uint32_t playback_ticks;
    int success;
    int index;

    for (index = 1; index < argc; index++) {
        if (arg_equals(argv[index], "-h") ||
            arg_equals(argv[index], "/?")) {
            print_usage();
            return 0;
        } else if (arg_equals(argv[index], "-auto")) {
            automatic = 1;
        } else if (arg_equals(argv[index], "-quiet")) {
            quiet = 1;
        } else if (argv[index][0] != '-' && !filename_set) {
            filename = argv[index];
            filename_set = 1;
        } else {
            printf("Unknown or duplicate argument: %s\n", argv[index]);
            print_usage();
            return 1;
        }
    }

    printf("=== Native Gravis Ultrasound MOD Demo ===\n\n");
    ultrasnd = getenv("ULTRASND");
    printf("ULTRASND: %s\n", ultrasnd ? ultrasnd : "not set");

    memset(&config, 0, sizeof(config));
    config.backend = MOD_BACKEND_GUS;
    config.master_volume = volume;

    printf("Initializing GF1... ");
    error = retro_mod_init(&config);
    if (error != MOD_OK) {
        printf("FAILED (%s)\n", mod_error_name(error));
        printf("Set ULTRASND, for example: SET ULTRASND=240,3,3,5,5\n");
        return 1;
    }
    printf("OK\n");
    printf("GF1 DRAM: %lu KB, voices: %u, output: %u Hz\n",
           retro_gus_get_dram_size() >> 10,
           retro_gus_get_active_voices(),
           retro_mod_get_mix_freq());

    printf("Loading %s... ", filename);
    error = retro_mod_load(filename);
    if (error == MOD_ERR_FILE_NOT_FOUND && !filename_set) {
        printf("not found\n");
        filename = FALLBACK_MOD_FILE;
        printf("Loading fallback %s... ", filename);
        error = retro_mod_load(filename);
    }
    if (error != MOD_OK) {
        printf("FAILED (%s)\n", mod_error_name(error));
        retro_mod_shutdown();
        return 1;
    }
    retro_mod_get_song_info(&song);
    printf("OK\n");
    printf("Song: %.20s\n", song.name);
    printf("Channels: %u, patterns: %u, positions: %u\n",
           song.num_channels, song.num_patterns, song.song_length);

    printf("Starting hardware playback... ");
    error = retro_mod_play();
    if (error != MOD_OK) {
        printf("FAILED (%s)\n", mod_error_name(error));
        retro_mod_unload();
        retro_mod_shutdown();
        return 1;
    }
    playback_started = bios_ticks();
    if (!quiet) {
        printf("OK\n\n");
        printf("Controls: ESC=Quit  R=Restart  +/-=Volume\n");
        printf("------------------------------------------------------------\n");
    }

    if (!automatic) retro_keyboard_init();

    while (retro_mod_is_playing()) {
        uint8_t position;
        uint8_t row;
        uint8_t channel;

        retro_mod_service();
        if (!automatic) retro_keyboard_update();

        if (!automatic && retro_key_down(KEY_ESC)) break;

        if (!automatic && retro_key_pressed(KEY_R)) {
            retro_mod_stop();
            error = retro_mod_play();
            if (error != MOD_OK) break;
            last_position = 0xFF;
            last_row = 0xFF;
        }

        if (!automatic && retro_key_pressed(KEY_EQUALS) && volume < 64) {
            volume = (uint8_t)(volume + 4);
            if (volume > 64) volume = 64;
            retro_mod_set_volume(volume);
        }
        if (!automatic && retro_key_pressed(KEY_MINUS) && volume > 0) {
            volume = volume < 4 ? 0 : (uint8_t)(volume - 4);
            retro_mod_set_volume(volume);
        }

        position = retro_mod_get_position();
        row = retro_mod_get_row();
        if (position != last_position || row != last_row) {
            last_position = position;
            last_row = row;
            row_changes++;
            if (automatic && !quiet &&
                (row_changes == 1 ||
                 row_changes % STATUS_ROW_INTERVAL == 0)) {
                printf("\rPos:%02u Pat:%02u Row:%02u Vol:%02u ",
                       position, retro_mod_get_pattern(), row, volume);
                for (channel = 0; channel < song.num_channels; channel++) {
                    mod_channel_info_t info;
                    retro_mod_get_channel_info(channel, &info);
                    draw_meter(info.volume);
                }
                printf(" Ov:%u", retro_mod_get_refill_overruns());
            }
            if (automatic && row_changes >= AUTO_ROW_CHANGES) break;
        }

        retro_mod_service();
    }

    overruns = retro_mod_get_refill_overruns();
    peak_pending = retro_gus_get_timer_peak_pending();
    playback_ticks = bios_ticks() - playback_started;
    success = overruns == 0 &&
              (!automatic || row_changes >= AUTO_ROW_CHANGES);
    printf("\n\nStopping...\n");
    if (!automatic) retro_keyboard_shutdown();
    retro_mod_stop();
    retro_mod_unload();
    retro_mod_shutdown();

    printf("GF1 timer overruns: %u\n", overruns);
    printf("GF1 peak pending ticks: %u\n", peak_pending);
    printf("Playback BIOS ticks: %lu\n", playback_ticks);
    if (automatic) printf("RESULT: %s\n", success ? "PASS" : "FAIL");
    return success ? 0 : 1;
}
