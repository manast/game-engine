/*
 * MOD Player Test - DOS executable for DOSBox testing
 *
 * Uses a generated known-good MOD plus deterministic PCM effects.
 * Interactive mode provides listening checks; -auto emits PASS/FAIL results.
 *
 * Auto-detects GUS from ULTRASND, with Sound Blaster as fallback.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <retro/gus.h>
#include <retro/mod_player.h>
#include <retro/keyboard.h>
#include <bios.h>
#include <dos.h>
#include <conio.h>

#define TEST_MOD_FILE       "ASSETS\\MODTEST.MOD"
#define TEST_SFX_ONESHOT    0
#define TEST_SFX_LOOP       1
#define ONESHOT_LENGTH      2048
#define LOOP_LENGTH         256
#define TEST_DURATION_TICKS 36
#define SFX_TIMEOUT_TICKS   36

#define EFFECT_PORTA_UP     0x0001
#define EFFECT_PORTA_DOWN   0x0002
#define EFFECT_VIBRATO      0x0004
#define EFFECT_VOLUME_DOWN  0x0008
#define EFFECT_TONE_PORTA   0x0010
#define EFFECT_TREMOLO      0x0020
#define EFFECT_VOLUME_UP    0x0040
#define EFFECT_ALL          0x007F

static uint8_t __far g_oneshot_pcm[ONESHOT_LENGTH];
static uint8_t __far g_loop_pcm[LOOP_LENGTH];
static int g_checks_run;
static int g_checks_failed;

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

static const char *gus_error_name(retro_gus_error_t error)
{
    switch (error) {
        case RETRO_GUS_OK:                  return "OK";
        case RETRO_GUS_ERR_ENV:             return "invalid ULTRASND";
        case RETRO_GUS_ERR_CONFIG:          return "invalid routing";
        case RETRO_GUS_ERR_NOT_FOUND:       return "GF1 not found";
        case RETRO_GUS_ERR_NO_DRAM:         return "GF1 DRAM not found";
        case RETRO_GUS_ERR_NOT_INITIALIZED: return "not initialized";
        case RETRO_GUS_ERR_RANGE:           return "range error";
    }
    return "unknown error";
}

/* Simple text-mode VU meter bar */
static void draw_meter(uint8_t vol, uint8_t max_width)
{
    uint8_t bar = (uint8_t)((uint16_t)vol * max_width / 64);
    uint8_t i;
    for (i = 0; i < bar; i++) putchar(0xDB);  /* solid block */
    for (; i < max_width; i++) putchar(0xB0);  /* light shade */
}

static uint32_t bios_ticks(void)
{
    long ticks = 0;
    _bios_timeofday(_TIME_GETCLOCK, &ticks);
    return (uint32_t)ticks;
}

static uint16_t service_for_ticks(uint16_t duration)
{
    uint32_t start = bios_ticks();
    uint16_t refills = 0;

    while ((uint32_t)(bios_ticks() - start) < duration) {
        if (retro_mod_service()) refills++;
    }
    return refills;
}

static void observe_tracker_effects(uint16_t *observed)
{
    mod_channel_info_t channel;
    uint8_t row = retro_mod_get_row();

    if (row == 2) {
        retro_mod_get_channel_info(0, &channel);
        if (channel.effect_cmd == 0x01 && channel.period < 428)
            *observed |= EFFECT_PORTA_UP;
        retro_mod_get_channel_info(1, &channel);
        if (channel.effect_cmd == 0x02 && channel.period > 339)
            *observed |= EFFECT_PORTA_DOWN;
        retro_mod_get_channel_info(2, &channel);
        if (channel.effect_cmd == 0x04 && channel.period != 285)
            *observed |= EFFECT_VIBRATO;
        retro_mod_get_channel_info(3, &channel);
        if (channel.effect_cmd == 0x0A && channel.volume < 48)
            *observed |= EFFECT_VOLUME_DOWN;
    } else if (row == 3) {
        retro_mod_get_channel_info(0, &channel);
        if (channel.effect_cmd == 0x03 &&
            channel.period >= 381 && channel.period < 404)
            *observed |= EFFECT_TONE_PORTA;
        retro_mod_get_channel_info(1, &channel);
        if (channel.effect_cmd == 0x07 && channel.volume != 48)
            *observed |= EFFECT_TREMOLO;
        retro_mod_get_channel_info(3, &channel);
        if (channel.effect_cmd == 0x0A && channel.volume > 30)
            *observed |= EFFECT_VOLUME_UP;
    }
}

static uint16_t service_for_ticks_with_effects(uint16_t duration,
                                               uint16_t *observed)
{
    uint32_t start = bios_ticks();
    uint16_t serviced = 0;

    *observed = 0;
    while ((uint32_t)(bios_ticks() - start) < duration) {
        if (retro_mod_service()) {
            serviced++;
            if (*observed != EFFECT_ALL) observe_tracker_effects(observed);
        }
    }
    return serviced;
}

static uint16_t service_until_sfx_stops(int8_t channel, uint16_t timeout)
{
    uint32_t start = bios_ticks();
    uint16_t refills = 0;

    while (retro_sfx_is_playing((uint8_t)channel) &&
           (uint32_t)(bios_ticks() - start) < timeout) {
        if (retro_mod_service()) refills++;
    }
    return refills;
}

static void wait_without_service(uint16_t duration)
{
    uint32_t start = bios_ticks();
    while ((uint32_t)(bios_ticks() - start) < duration) {
        /* Deliberately leave completed DMA halves pending. */
    }
}

static void check_result(const char *name, int passed)
{
    g_checks_run++;
    printf("  [%-34s] %s\n", name, passed ? "PASS" : "FAIL");
    fflush(stdout);
    if (!passed) g_checks_failed++;
}

static mod_error_t register_test_sfx(void)
{
    mod_sfx_def_t effect;
    uint16_t i;

    for (i = 0; i < ONESHOT_LENGTH; i++) {
        int16_t phase = (int16_t)(i & 63);
        int16_t wave;
        int16_t envelope = (int16_t)(((uint32_t)(ONESHOT_LENGTH - i) * 64)
                                     / ONESHOT_LENGTH);

        if (phase < 32) wave = (int16_t)(phase * 8 - 124);
        else wave = (int16_t)(124 - (phase - 32) * 8);
        g_oneshot_pcm[i] = (uint8_t)(int8_t)((wave * envelope) >> 6);
    }

    for (i = 0; i < LOOP_LENGTH; i++) {
        int16_t phase = (int16_t)(i & 31);
        int16_t wave = (phase < 16)
            ? (int16_t)(phase * 12 - 90)
            : (int16_t)(90 - (phase - 16) * 12);
        g_loop_pcm[i] = (uint8_t)(int8_t)wave;
    }

    memset(&effect, 0, sizeof(effect));
    effect.data = g_oneshot_pcm;
    effect.length = ONESHOT_LENGTH;
    effect.loop_start = 0xFFFF;
    effect.loop_end = 0xFFFF;
    effect.default_freq = 11025;
    effect.default_vol = 48;
    if (retro_sfx_register(TEST_SFX_ONESHOT, &effect) != MOD_OK)
        return MOD_ERR_INVALID_FORMAT;

    effect.data = g_loop_pcm;
    effect.length = LOOP_LENGTH;
    effect.loop_start = 0;
    effect.loop_end = LOOP_LENGTH;
    effect.default_freq = 8000;
    effect.default_vol = 32;
    return retro_sfx_register(TEST_SFX_LOOP, &effect);
}

static int run_automatic_validation(uint8_t starting_row)
{
    mod_channel_info_t channel_info;
    uint16_t refills;
    uint16_t observed_effects;
    uint8_t ending_row;
    int8_t sfx_channel;
    int8_t channels[MOD_SFX_CHANNELS];
    int i;
    int all_channels_valid = 1;
    int all_channels_stopped = 1;
    mod_error_t err;

    printf("\n--- MOD playback and DMA IRQs ---\n");
    refills = service_for_ticks_with_effects(TEST_DURATION_TICKS,
                                             &observed_effects);
    ending_row = retro_mod_get_row();
    retro_mod_get_channel_info(0, &channel_info);
    check_result("DMA halves serviced", refills >= 20);
    check_result("tracker row advanced", ending_row != starting_row);
    check_result("known note reached channel 0",
                 channel_info.instrument == 1 && channel_info.period != 0);
    check_result("shared tracker effects evolved",
                 observed_effects == EFFECT_ALL);
    check_result("MOD playback had no overruns",
                 retro_mod_get_refill_overruns() == 0);

    printf("\n--- PCM SFX mixed with MOD ---\n");
    sfx_channel = retro_sfx_play(TEST_SFX_ONESHOT, 0, 20, 128);
    check_result("one-shot allocated a channel", sfx_channel >= 0);
    check_result("one-shot became active",
                 sfx_channel >= 0 &&
                 retro_sfx_is_playing((uint8_t)sfx_channel));
    if (sfx_channel >= 0) {
        refills = service_until_sfx_stops(sfx_channel, SFX_TIMEOUT_TICKS);
        printf("  One-shot DMA refills: %u\n", refills);
        fflush(stdout);
        check_result("one-shot consumed DMA refills", refills > 0);
        check_result("one-shot duration near 200 ms",
                     refills >= 8 && refills <= 12);
        check_result("one-shot completed",
                     !retro_sfx_is_playing((uint8_t)sfx_channel));
    } else {
        check_result("one-shot consumed DMA refills", 0);
        check_result("one-shot duration near 200 ms", 0);
        check_result("one-shot completed", 0);
    }
    check_result("MOD plus SFX had no overruns",
                 retro_mod_get_refill_overruns() == 0);

    printf("\n--- SFX channel priority ---\n");
    for (i = 0; i < MOD_SFX_CHANNELS; i++) {
        channels[i] = retro_sfx_play(TEST_SFX_LOOP, 0,
                                     (uint8_t)(10 + i), 128);
        if (channels[i] < 0) all_channels_valid = 0;
    }
    check_result("four SFX channels allocated", all_channels_valid);
    check_result("lower priority was rejected",
                 retro_sfx_play(TEST_SFX_LOOP, 0, 5, 128) < 0);
    check_result("higher priority stole a channel",
                 retro_sfx_play(TEST_SFX_LOOP, 0, 50, 128) >= 0);
    retro_sfx_stop_all();
    for (i = 0; i < MOD_SFX_CHANNELS; i++) {
        if (retro_sfx_is_playing((uint8_t)i)) all_channels_stopped = 0;
    }
    check_result("stop-all released every channel", all_channels_stopped);

    printf("\n--- SFX-only playback ---\n");
    retro_mod_stop();
    retro_mod_unload();
    err = retro_mod_play_sfx_only();
    check_result("SFX-only DMA started", err == MOD_OK);
    if (err == MOD_OK) {
        sfx_channel = retro_sfx_play_simple(TEST_SFX_ONESHOT, 20);
        check_result("SFX-only one-shot started", sfx_channel >= 0);
        if (sfx_channel >= 0) {
            service_until_sfx_stops(sfx_channel, SFX_TIMEOUT_TICKS);
            check_result("SFX-only one-shot completed",
                         !retro_sfx_is_playing((uint8_t)sfx_channel));
        } else {
            check_result("SFX-only one-shot completed", 0);
        }
        check_result("SFX-only playback had no overruns",
                     retro_mod_get_refill_overruns() == 0);

        printf("\n--- Deadline diagnostic ---\n");
        wait_without_service(6);
        check_result("starvation increments overruns",
                     retro_mod_get_refill_overruns() > 0);
    } else {
        check_result("SFX-only one-shot started", 0);
        check_result("SFX-only one-shot completed", 0);
        check_result("SFX-only playback had no overruns", 0);
        check_result("starvation increments overruns", 0);
    }

    printf("\nChecks: %d passed, %d failed\n",
           g_checks_run - g_checks_failed, g_checks_failed);
    return g_checks_failed == 0;
}

static int run_gus_automatic_validation(uint8_t starting_row)
{
    mod_channel_info_t channel_info;
    uint16_t ticks;
    uint16_t observed_effects;
    uint8_t ending_row;

    printf("\n--- Native GF1 MOD playback ---\n");
    ticks = service_for_ticks_with_effects(TEST_DURATION_TICKS,
                                           &observed_effects);
    ending_row = retro_mod_get_row();
    retro_mod_get_channel_info(0, &channel_info);
    check_result("GF1 timer ticks serviced", ticks >= 20);
    check_result("tracker row advanced", ending_row != starting_row);
    check_result("known note reached channel 0",
                 channel_info.instrument == 1 && channel_info.period != 0);
    check_result("shared tracker effects evolved",
                 observed_effects == EFFECT_ALL);
    check_result("GUS playback had no overruns",
                 retro_mod_get_refill_overruns() == 0);

    printf("\nChecks: %d passed, %d failed\n",
           g_checks_run - g_checks_failed, g_checks_failed);
    return g_checks_failed == 0;
}

int main(int argc, char *argv[])
{
    mod_error_t err;
    mod_song_info_t info;
    mod_channel_info_t ch;
    mod_backend_t requested_backend = MOD_BACKEND_AUTO;
    mod_backend_t active_backend;
    uint8_t last_pos = 0xFF;
    uint8_t last_row = 0xFF;
    const char *blaster;
    const char *ultrasnd;
    const char *mod_file = TEST_MOD_FILE;
    uint16_t mix_freq = MOD_QUALITY_AUTO;
    uint16_t overruns;
    uint8_t automatic = 0;
    uint8_t sfx_only = 0;
    uint8_t automatic_stereo = 0;
    uint8_t manual_stereo = 1;
    uint8_t custom_mod = 0;
    int success;
    int i;

    /* Parse command line: [file.mod], backend, mode, and SB quality. */
    for (i = 1; i < argc; i++) {
        if (arg_equals(argv[i], "-auto")) {
            automatic = 1;
        } else if (arg_equals(argv[i], "-stereo")) {
            automatic_stereo = 1;
            manual_stereo = 1;
        } else if (arg_equals(argv[i], "-mono")) {
            automatic_stereo = 0;
            manual_stereo = 0;
        } else if (arg_equals(argv[i], "-sfx")) {
            sfx_only = 1;
        } else if (arg_equals(argv[i], "-gus")) {
            requested_backend = MOD_BACKEND_GUS;
        } else if (arg_equals(argv[i], "-sb")) {
            requested_backend = MOD_BACKEND_SB;
        } else if (arg_equals(argv[i], "-q") && i + 1 < argc) {
            i++;
            if (arg_equals(argv[i], "auto"))        mix_freq = MOD_QUALITY_AUTO;
            else if (arg_equals(argv[i], "xt"))     mix_freq = MOD_QUALITY_XT;
            else if (arg_equals(argv[i], "lowest")) mix_freq = MOD_QUALITY_LOWEST;
            else if (arg_equals(argv[i], "low"))    mix_freq = MOD_QUALITY_LOW;
            else if (arg_equals(argv[i], "med"))    mix_freq = MOD_QUALITY_MEDIUM;
            else if (arg_equals(argv[i], "high"))   mix_freq = MOD_QUALITY_HIGH;
            else if (arg_equals(argv[i], "best"))   mix_freq = MOD_QUALITY_BEST;
            else mix_freq = (uint16_t)atoi(argv[i]);
        } else if (arg_equals(argv[i], "-h")) {
            printf("Usage: modtest [file.mod] [-gus|-sb] [-auto] ");
            printf("[-stereo|-mono] [-sfx] ");
            printf("[-q auto|xt|lowest|low|med|high|best|<freq>]\n");
            printf("  -gus   = force native GF1 playback from ULTRASND\n");
            printf("  -sb    = force Sound Blaster DMA playback\n");
            printf("  -auto  = bounded hardware checks; returns DOS errorlevel\n");
            printf("  -stereo = stereo output (interactive default)\n");
            printf("  -mono   = lower-cost mono output\n");
            printf("  -sfx   = interactive SFX-only listening mode\n");
            printf("  auto   = benchmark CPU (default)\n");
            printf("  xt     =  5512 Hz (8088 4.77MHz PC/XT)\n");
            printf("  lowest =  8000 Hz (8086 10MHz)\n");
            printf("  low    = 11025 Hz (286 8-12MHz)\n");
            printf("  med    = 16000 Hz (286 25MHz)\n");
            printf("  high   = 22050 Hz (386+)\n");
            printf("  best   = 44100 Hz (486+)\n");
            return 0;
        } else if (argv[i][0] != '-' && !custom_mod) {
            mod_file = argv[i];
            custom_mod = 1;
        } else {
            printf("Unknown or duplicate argument: %s\n", argv[i]);
            printf("Run MODTEST -H for usage.\n");
            return 1;
        }
    }

    if (automatic) {
        sfx_only = 0;
        if (custom_mod) {
            printf("-AUTO requires the deterministic %s fixture.\n",
                   TEST_MOD_FILE);
            return 1;
        }
    }
    if (sfx_only && requested_backend == MOD_BACKEND_GUS) {
        printf("-SFX is currently Sound Blaster-only.\n");
        return 1;
    }

    printf("=== Retro Engine MOD/SFX Validation ===\n\n");

    /* Show BLASTER env for diagnostics */
    blaster = getenv("BLASTER");
    if (blaster) {
        printf("BLASTER env: %s\n", blaster);
    } else {
        printf("BLASTER env: not set\n");
    }
    ultrasnd = getenv("ULTRASND");
    if (ultrasnd) {
        printf("ULTRASND env: %s\n", ultrasnd);
    } else {
        printf("ULTRASND env: not set\n");
    }

    /* Initialize the requested backend. AUTO tries GUS, then SB. */
    {
        mod_config_t cfg;
        memset(&cfg, 0, sizeof(cfg));
        cfg.backend = sfx_only ? MOD_BACKEND_SB : requested_backend;
        cfg.mix_freq = mix_freq;
        cfg.master_volume = 64;
        cfg.interpolation = 1;
        cfg.stereo = automatic ? automatic_stereo : manual_stereo;

        if (cfg.backend == MOD_BACKEND_SB && mix_freq == MOD_QUALITY_AUTO)
            printf("Benchmarking CPU... ");
        else if (cfg.backend == MOD_BACKEND_SB)
            printf("Mix rate: %u Hz\n", mix_freq);
        printf("Initializing audio... ");
        err = retro_mod_init(&cfg);
    }
    if (err != MOD_OK) {
        printf("FAILED (error %d)\n", err);
        if (requested_backend == MOD_BACKEND_GUS) {
            retro_gus_error_t gus_error = retro_gus_init(NULL);
            printf("GF1 diagnostic: %s (error %d)\n",
                   gus_error_name(gus_error), gus_error);
            if (gus_error == RETRO_GUS_OK) retro_gus_shutdown();
        }
        if (err == MOD_ERR_NO_SOUNDCARD)
            printf("Requested audio hardware was not found.\n");
        else if (err == MOD_ERR_DMA_ALLOC)
            printf("Could not allocate DMA buffer!\n");
        return 1;
    }
    printf("OK\n");
    active_backend = retro_mod_get_backend();
    if (active_backend == MOD_BACKEND_GUS) {
        printf("Backend: native GF1, DRAM: %lu KB, voices: %u, rate: %u Hz\n",
               retro_gus_get_dram_size() >> 10,
               retro_gus_get_active_voices(), retro_mod_get_mix_freq());
    } else {
        printf("Backend: Sound Blaster, mix rate: %u Hz\n",
               retro_mod_get_mix_freq());
    }

    if (active_backend == MOD_BACKEND_SB) {
        err = register_test_sfx();
        if (err != MOD_OK) {
            printf("Registering test SFX... FAILED (error %d)\n", err);
            retro_mod_shutdown();
            return 1;
        }
    }

    if (!sfx_only) {
        printf("Loading %s... ", mod_file);
        err = retro_mod_load(mod_file);
        if (err != MOD_OK) {
            printf("FAILED (error %d)\n", err);
            retro_mod_shutdown();
            return 1;
        }

        retro_mod_get_song_info(&info);
        printf("OK\n");
        printf("Song: %.20s, channels: %u, patterns: %u\n",
               info.name, info.num_channels, info.num_patterns);
    } else {
        memset(&info, 0, sizeof(info));
    }

    printf("Starting playback... ");
    err = sfx_only ? retro_mod_play_sfx_only() : retro_mod_play();
    if (err != MOD_OK) {
        printf("FAILED (error %d)\n", err);
        retro_mod_unload();
        retro_mod_shutdown();
        return 1;
    }
    printf("OK\n\n");

    if (automatic) {
        if (active_backend == MOD_BACKEND_GUS) {
            success = run_gus_automatic_validation(retro_mod_get_row());
        } else {
            success = run_automatic_validation(retro_mod_get_row());
        }
        retro_mod_stop();
        retro_mod_unload();
        retro_mod_shutdown();
        printf("RESULT: %s\n", success ? "PASS" : "FAIL");
        return success ? 0 : 1;
    }

    if (active_backend == MOD_BACKEND_GUS) {
        printf("Listening mode: native GF1 MOD\n");
    } else {
        printf("Listening mode: %s\n", sfx_only ? "SFX only" : "MOD plus SFX");
        printf("1 = left SFX, 2/Space = center SFX, 3 = right SFX\n");
    }
    printf("Press ESC to quit\n");
    printf("------------------------------------\n");

    retro_keyboard_init();

    while (1) {
        uint8_t pos, row;

        retro_mod_service();
        retro_keyboard_update();

        if (retro_key_down(KEY_ESC)) break;

        if (active_backend == MOD_BACKEND_SB) {
            if (retro_key_pressed(KEY_1))
                retro_sfx_play(TEST_SFX_ONESHOT, 0, 20, 0);
            if (retro_key_pressed(KEY_2) || retro_key_pressed(KEY_SPACE))
                retro_sfx_play(TEST_SFX_ONESHOT, 0, 20, 128);
            if (retro_key_pressed(KEY_3))
                retro_sfx_play(TEST_SFX_ONESHOT, 0, 20, 255);
        }

        pos = retro_mod_get_position();
        row = retro_mod_get_row();

        if (!sfx_only && (pos != last_pos || row != last_row)) {
            last_pos = pos;
            last_row = row;

            printf("\rPos:%02d Pat:%02d Row:%02d  ",
                   pos, retro_mod_get_pattern(), row);

            for (i = 0; i < info.num_channels; i++) {
                retro_mod_get_channel_info((uint8_t)i, &ch);
                printf("Ch%d:", i);
                draw_meter(ch.volume, 8);
                putchar(' ');
            }
            printf("Ov:%u", retro_mod_get_refill_overruns());
        }

        {
            volatile int delay;
            for (delay = 0; delay < 5000; delay++);
        }
        retro_mod_service();
    }

    printf("\n\nStopping...\n");

    overruns = retro_mod_get_refill_overruns();
    retro_keyboard_shutdown();
    retro_mod_stop();
    retro_mod_unload();
    retro_mod_shutdown();

    printf("Timing overruns: %u\n", overruns);
    printf("RESULT: %s\n", overruns == 0 ? "PASS" : "FAIL");
    return overruns == 0 ? 0 : 1;
}
