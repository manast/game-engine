/* Skipstone: music on the FM chip, effects on the Sound Blaster. */

#include <i86.h>
#include <string.h>
#include <retro/pcm_stream.h>
#include <retro/rad_player.h>
#define EFFECT_TABLE
#include "skip.h"

static uint8_t __far g_tune[TUNE_MOST];
static uint8_t g_chip;              /* there is one for the music */
static uint8_t g_music;             /* it has a tune */
static uint8_t g_by_hand;

/* by_hand is for the timing model: sound_tick() then plays the music from the
 * main loop, so that its cost is counted. */
void sound_start(uint8_t quiet, uint8_t by_hand)
{
    g_by_hand = by_hand;
    if (quiet) return;
    retro_pcm_init();
    g_chip = retro_rad_init(0x388) == RAD_OK;
}

/* Copies the tune and starts it. This sets the timer interrupt, so clocks that
 * share it have to be stopped before. */
uint16_t sound_tune(const uint8_t __far *tune, uint16_t bytes)
{
    if (!g_chip) return 0;
    g_music = 0;
    retro_rad_unload();
    _fmemcpy(g_tune, tune, bytes);
    if (retro_rad_use(g_tune, bytes, 0) != RAD_OK) return 0;
    g_music = 1;
    retro_rad_set_looping(1);
    retro_rad_play();
    return retro_rad_get_hertz();
}

void sound_stop(void)
{
    if (g_chip) retro_rad_shutdown();
    g_chip = g_music = 0;
    retro_pcm_shutdown();
}

void sound_quiet(void)
{
    retro_pcm_silence();
}

void sound_frame(void)
{
    retro_pcm_update();
}

void sound_tick(void)
{
    static uint8_t part;

    if (!g_by_hand || !g_music) return;
    part += 50;
    if (part < 70) return;
    part -= 70;
    retro_rad_tick();
}

void effect(uint8_t number)
{
    static const uint8_t priority[FX_COUNT] = {
        1, 1, 1, 2, 2, 4, 7, 6, 2, 5, 8, 6, 5
    };

    retro_pcm_play(g_effects + effect_table[number].offset,
                   effect_table[number].length, priority[number]);
}

void music(uint8_t order)
{
    if (!g_music) return;
    _disable();
    retro_rad_set_position(order, 0);
    _enable();
}
