/* Skipstone: the opening screen, "1.44 Entertainment". It hides the first load.
 * Only the palette moves: the light comes up, and twice a gleam runs over the
 * figures and the shutter of the diskette. */

#include <conio.h>
#include <retro/keyboard.h>
#include <retro/modex.h>
#include "skip.h"

/* art/label.py: the figures have their 12 tones once for each of 12 slanted
 * bands, and the shutter its 7 tones for 6 bands that are twice as wide. */
#define FIGURES       60
#define FIGURE_TONES  12
#define SHUTTER       204
#define SHUTTER_TONES 7

#define FULL    32                  /* light */
#define GLEAM   48                  /* frames for one gleam */
#define STAY    50                  /* frames after the last one */

static uint8_t g_label[768], g_shown[768];
static uint8_t g_there, g_skip;

/* Turns the tones of a band toward white, by `part` of 32. */
static void lighten(uint16_t color, uint8_t tones, uint8_t part)
{
    uint8_t *c = g_shown + color * 3;

    for (tones *= 3; tones; tones--, c++) *c += (63 - *c) * part >> 5;
}

/* One frame. `band` is the one with the gleam, from 0 to 11, others for none. */
static void light_frame(uint8_t light, int8_t band)
{
    uint16_t i;
    int8_t k;

    for (i = 0; i < 768; i++) {
        g_shown[i] = (uint8_t)(g_label[i] * light / FULL);
    }
    for (k = band - 1; k <= band + 1; k++) {
        uint8_t part = k == band ? 22 : 8;
        if (k < 0 || k > 11) continue;
        lighten(FIGURES + k * FIGURE_TONES, FIGURE_TONES, part);
        if (!(k & 1)) {
            lighten(SHUTTER + (k >> 1) * SHUTTER_TONES, SHUTTER_TONES, part);
        }
    }
    while (inp(0x3DA) & 8) {}
    while (!(inp(0x3DA) & 8)) {}
    retro_modex_palette_set_range(0, 128, g_shown);
    retro_modex_palette_set_range(128, 128, g_shown + 384);
    retro_keyboard_update();
    if (retro_keyboard_any_key()) g_skip = 1;
}

static void gleam(void)
{
    uint8_t i;

    for (i = 0; i < GLEAM && !g_skip; i++) {
        light_frame(FULL, (int8_t)(i * 14 / GLEAM) - 1);
    }
    if (!g_skip) light_frame(FULL, -9);
}

/* Without a picture the game starts all the same. */
void label_open(void)
{
    uint8_t i;

    g_there = label_show(g_label);
    if (!g_there) return;
    for (i = 0; i <= FULL && !g_skip; i++) light_frame(i, -9);
    gleam();
    light_frame(FULL, -9);
}

void label_close(void)
{
    uint8_t i;

    if (!g_there) return;
    gleam();
    for (i = 0; i < STAY && !g_skip; i++) light_frame(FULL, -9);
    for (i = FULL; i; i -= 2) light_frame(i - 2, -9);
}
