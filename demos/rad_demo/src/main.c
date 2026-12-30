/*
 * RAD Player Test - DOS executable for DOSBox testing
 *
 * Loads a Reality Adlib Tracker .RAD file and plays it via OPL2/OPL3.
 * Press ESC to quit, P to pause/resume, +/- for volume.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <retro/rad_player.h>
#include <retro/keyboard.h>
#include <dos.h>

static const char *opl_type_name(uint8_t type)
{
    switch (type) {
        case OPL_TYPE_OPL2: return "OPL2 (Adlib)";
        case OPL_TYPE_OPL3: return "OPL3 (SB Pro 2+)";
        default:            return "None";
    }
}

static const char *rad_error_str(int err)
{
    switch (err) {
        case RAD_OK:                 return "OK";
        case RAD_ERR_NO_OPL:         return "No OPL chip detected";
        case RAD_ERR_FILE_NOT_FOUND: return "File not found";
        case RAD_ERR_BAD_FORMAT:     return "Not a valid RAD file";
        case RAD_ERR_BAD_VERSION:    return "Unsupported RAD version";
        case RAD_ERR_BAD_DATA:       return "Corrupt RAD data";
        case RAD_ERR_NO_MEMORY:      return "Out of memory";
        case RAD_ERR_ALREADY_INIT:   return "Already initialized";
        case RAD_ERR_NOT_INIT:       return "Not initialized";
        case RAD_ERR_NOT_LOADED:     return "No song loaded";
        default:                     return "Unknown error";
    }
}

static void draw_bar(uint8_t pos, uint8_t total, uint8_t width)
{
    uint8_t filled;
    uint8_t i;

    if (total == 0) total = 1;
    filled = (uint8_t)((uint16_t)pos * width / total);

    putchar('[');
    for (i = 0; i < filled; i++) putchar(0xDB);
    for (; i < width; i++) putchar(0xB0);
    putchar(']');
}

int main(int argc, char *argv[])
{
    const char *filename = "ASSETS\\Grid.rad";
    int err;
    uint8_t last_order = 0xFF;
    uint8_t last_line = 0xFF;
    uint8_t volume = 64;
    uint8_t paused = 0;

    if (argc > 1) {
        if (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "/?") == 0) {
            printf("Usage: radtest [filename.rad]\n");
            printf("  Default: ASSETS\\Grid.rad\n\n");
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

    printf("=== Retro Engine RAD Player Test ===\n\n");

    printf("Detecting OPL chip... ");
    err = retro_rad_init(0x388);
    if (err != RAD_OK) {
        printf("FAILED (%s)\n", rad_error_str(err));
        return 1;
    }
    printf("OK - %s\n", opl_type_name(retro_rad_get_opl_type()));

    printf("Loading %s... ", filename);
    err = retro_rad_load(filename);
    if (err != RAD_OK) {
        printf("FAILED (%s)\n", rad_error_str(err));
        retro_rad_shutdown();
        return 1;
    }
    printf("OK\n\n");

    if (retro_rad_get_description()) {
        printf("Description:\n%s\n\n", retro_rad_get_description());
    }

    printf("Speed:    %u\n", retro_rad_get_speed());
    printf("Refresh:  %u Hz\n", retro_rad_get_hertz());
    printf("Volume:   %u/64\n\n", volume);

    retro_rad_set_looping(1);

    printf("Starting playback... ");
    err = retro_rad_play();
    if (err != RAD_OK) {
        printf("FAILED (%s)\n", rad_error_str(err));
        retro_rad_unload();
        retro_rad_shutdown();
        return 1;
    }
    printf("OK\n\n");

    printf("Controls: ESC=Quit  P=Pause  +/-=Volume  L=Loop  R=Restart\n");
    printf("------------------------------------------------------------\n");

    retro_keyboard_init();

    while (1) {
        uint8_t order, line, total;

        retro_keyboard_update();

        if (retro_key_down(KEY_ESC)) break;

        if (!retro_rad_is_playing() && !paused) {
            printf("\n\nSong finished.\n");
            break;
        }

        if (retro_key_pressed(KEY_P)) {
            paused = !paused;
            retro_rad_set_paused(paused);
        }

        if (retro_key_pressed(KEY_EQUALS)) {
            if (volume < 64) {
                volume += 4;
                if (volume > 64) volume = 64;
                retro_rad_set_volume(volume);
            }
        }

        if (retro_key_pressed(KEY_MINUS)) {
            if (volume > 0) {
                if (volume < 4) volume = 0;
                else volume -= 4;
                retro_rad_set_volume(volume);
            }
        }

        if (retro_key_pressed(KEY_L)) {
            static uint8_t looping = 1;
            looping = !looping;
            retro_rad_set_looping(looping);
        }

        if (retro_key_pressed(KEY_R)) {
            retro_rad_set_position(0, 0);
        }

        order = retro_rad_get_order();
        line = retro_rad_get_line();

        if (order != last_order || line != last_line) {
            last_order = order;
            last_line = line;
            total = retro_rad_get_order_count();

            printf("\rOrd:%02u/%02u Pat:%02u Line:%02u Vol:%02u %s ",
                   order, total ? (uint8_t)(total - 1) : 0,
                   retro_rad_get_pattern(), line,
                   volume,
                   paused ? "[PAUSED]" : "       ");

            draw_bar(order, total ? total : 1, 20);
        }

        {
            volatile int delay;
            for (delay = 0; delay < 5000; delay++);
        }
    }

    printf("\n\nStopping...\n");

    retro_keyboard_shutdown();
    retro_rad_stop();
    retro_rad_unload();
    retro_rad_shutdown();

    printf("Done!\n");
    return 0;
}
