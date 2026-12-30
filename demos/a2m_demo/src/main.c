/*
 * A2M Player Test - DOS executable for DOSBox testing
 *
 * Loads an Adlib Tracker II .A2M file and plays it via OPL2/OPL3.
 * Displays song info and playback position.
 * Press ESC to quit, P to pause/resume, +/- for volume.
 *
 * Usage: a2mtest [filename.a2m]
 *   Default: ASSETS\FM63B_RV.A2M
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <retro/a2m_player.h>
#include <retro/keyboard.h>
#include <dos.h>

/* OPL type names */
static const char *opl_type_name(uint8_t type)
{
    switch (type) {
        case OPL_TYPE_OPL2: return "OPL2 (Adlib)";
        case OPL_TYPE_OPL3: return "OPL3 (SB Pro 2+)";
        default:            return "None";
    }
}

/* Error code to string */
static const char *a2m_error_str(int err)
{
    switch (err) {
        case A2M_OK:                 return "OK";
        case A2M_ERR_NO_OPL:        return "No OPL chip detected";
        case A2M_ERR_FILE_NOT_FOUND: return "File not found";
        case A2M_ERR_BAD_FORMAT:     return "Not a valid A2M file";
        case A2M_ERR_BAD_VERSION:    return "Unsupported A2M version";
        case A2M_ERR_BAD_CRC:        return "CRC check failed";
        case A2M_ERR_DECOMPRESS:     return "Decompression failed";
        case A2M_ERR_NO_MEMORY:      return "Out of memory";
        case A2M_ERR_ALREADY_INIT:   return "Already initialized";
        case A2M_ERR_NOT_INIT:       return "Not initialized";
        case A2M_ERR_NOT_LOADED:     return "No song loaded";
        default:                     return "Unknown error";
    }
}

/* Simple text-mode progress bar */
static void draw_bar(uint8_t pos, uint8_t total, uint8_t width)
{
    uint8_t filled;
    uint8_t i;

    if (total == 0) total = 1;
    filled = (uint8_t)((uint16_t)pos * width / total);

    putchar('[');
    for (i = 0; i < filled; i++) putchar(0xDB);    /* solid block */
    for (; i < width; i++) putchar(0xB0);           /* light shade */
    putchar(']');
}

int main(int argc, char *argv[])
{
    const char *filename = "ASSETS\\FM63B_RV.A2M";
    int err;
    uint8_t last_pos = 0xFF;
    uint8_t last_row = 0xFF;
    uint8_t volume = 63;
    uint8_t paused = 0;
    const a2m_player_state_t *state;

    /* Parse command line */
    if (argc > 1) {
        if (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "/?") == 0) {
            printf("Usage: a2mtest [filename.a2m]\n");
            printf("  Default: ASSETS\\FM63B_RV.A2M\n\n");
            printf("Controls:\n");
            printf("  ESC     Quit\n");
            printf("  P       Pause / Resume\n");
            printf("  +/-     Volume up / down\n");
            printf("  L       Toggle looping\n");
            printf("  R       Restart from beginning\n");
            return 0;
        }
        filename = argv[1];
    }

    printf("=== Retro Engine A2M Player Test ===\n\n");

    /* Initialize OPL hardware */
    printf("Detecting OPL chip... ");
    err = retro_a2m_init(0x388);
    if (err != A2M_OK) {
        printf("FAILED (%s)\n", a2m_error_str(err));
        return 1;
    }
    printf("OK - %s\n", opl_type_name(retro_a2m_get_opl_type()));

    /* Load A2M file */
    printf("Loading %s... ", filename);
    err = retro_a2m_load(filename);
    if (err != A2M_OK) {
        printf("FAILED (%s)\n", a2m_error_str(err));
        retro_a2m_shutdown();
        return 1;
    }
    printf("OK\n\n");

    /* Display song info */
    state = retro_a2m_get_state();
    printf("Song:     %s\n", retro_a2m_get_song_name());
    printf("Composer: %s\n", retro_a2m_get_composer());
    if (state && state->songdata) {
        uint8_t song_len = 0;
        while (song_len < A2M_MAX_ORDER &&
               state->songdata->pattern_order[song_len] != 0xFF) {
            song_len++;
        }
        printf("Speed:    %d  Tempo: %d\n",
               state->songdata->tempo, state->songdata->speed);
        printf("Length:   %d orders\n", song_len);
    }
    printf("Volume:   %d/63\n\n", volume);

    /* Enable looping */
    retro_a2m_set_looping(1);

    /* Start playback */
    printf("Starting playback... ");
    err = retro_a2m_play();
    if (err != A2M_OK) {
        printf("FAILED (%s)\n", a2m_error_str(err));
        retro_a2m_unload();
        retro_a2m_shutdown();
        return 1;
    }
    printf("OK\n\n");

    printf("Controls: ESC=Quit  P=Pause  +/-=Volume  L=Loop  R=Restart\n");
    printf("------------------------------------------------------------\n");

    /* Install keyboard handler */
    retro_keyboard_init();

    /* Main display loop */
    while (1) {
        uint8_t pos, row;

        retro_keyboard_update();

        /* ESC = quit */
        if (retro_key_down(KEY_ESC)) break;

        /* Check if song ended (non-looping) */
        if (!retro_a2m_is_playing() && !paused) {
            printf("\n\nSong finished.\n");
            break;
        }

        /* P = toggle pause */
        if (retro_key_pressed(KEY_P)) {
            paused = !paused;
            retro_a2m_set_paused(paused);
        }

        /* +/= = volume up */
        if (retro_key_pressed(KEY_EQUALS)) {
            if (volume < 63) {
                volume += 4;
                if (volume > 63) volume = 63;
                retro_a2m_set_volume(volume);
            }
        }

        /* - = volume down */
        if (retro_key_pressed(KEY_MINUS)) {
            if (volume > 0) {
                if (volume < 4) volume = 0;
                else volume -= 4;
                retro_a2m_set_volume(volume);
            }
        }

        /* L = toggle looping */
        if (retro_key_pressed(KEY_L)) {
            static uint8_t looping = 1;
            looping = !looping;
            retro_a2m_set_looping(looping);
        }

        /* R = restart */
        if (retro_key_pressed(KEY_R)) {
            retro_a2m_set_position(0, 0);
        }

        /* Update display when position changes */
        pos = retro_a2m_get_position();
        row = retro_a2m_get_row();

        if (pos != last_pos || row != last_row) {
            uint8_t total;

            last_pos = pos;
            last_row = row;

            total = 1;
            if (state && state->songdata) {
                uint8_t n = 0;
                while (n < A2M_MAX_ORDER &&
                       state->songdata->pattern_order[n] != 0xFF) {
                    n++;
                }
                if (n > 0) total = n;
            }

            printf("\rOrd:%02d/%02d Pat:%02d Row:%02d Vol:%02d %s ",
                   pos, total - 1,
                   retro_a2m_get_pattern(), row,
                   volume,
                   paused ? "[PAUSED]" : "       ");

            draw_bar(pos, total, 20);
        }

        /* Small delay to avoid hammering the CPU */
        {
            volatile int delay;
            for (delay = 0; delay < 5000; delay++);
        }
    }

    printf("\n\nStopping...\n");

    retro_keyboard_shutdown();
    retro_a2m_stop();
    retro_a2m_unload();
    retro_a2m_shutdown();

    printf("Done!\n");
    return 0;
}
