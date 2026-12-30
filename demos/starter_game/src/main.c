/* Minimal Retro Game Engine starter: Mode X, input, update, draw, flip. */

#include <stddef.h>
#include <stdint.h>
#include "retro/cpu.h"
#include "retro/keyboard.h"
#include "retro/modex.h"

#define PLAYER_WIDTH  16
#define PLAYER_HEIGHT 16

int main(void)
{
    int running = 1;
    int16_t player_x = 152;
    int16_t player_y = 92;
    retro_modex_error_t error;

    if (!retro_require_386()) return 1;

    error = retro_modex_init(MODEX_HEIGHT_200, NULL);
    if (error != RETRO_MODEX_OK) {
        return 1;
    }

    retro_keyboard_init();

    while (running) {
        retro_keyboard_update();

        if (retro_key_pressed(KEY_ESC)) {
            running = 0;
        }
        if (retro_key_down(KEY_LEFT) && player_x > 0) {
            player_x -= 2;
        }
        if (retro_key_down(KEY_RIGHT) && player_x < MODEX_WIDTH - PLAYER_WIDTH) {
            player_x += 2;
        }
        if (retro_key_down(KEY_UP) && player_y > 0) {
            player_y -= 2;
        }
        if (retro_key_down(KEY_DOWN) && player_y < MODEX_HEIGHT_200 - PLAYER_HEIGHT) {
            player_y += 2;
        }

        retro_modex_clear(1);
        retro_modex_fill_rect(player_x, player_y,
                              PLAYER_WIDTH, PLAYER_HEIGHT, 14);
        retro_modex_flip();
    }

    retro_keyboard_shutdown();
    retro_modex_shutdown();
    return 0;
}
