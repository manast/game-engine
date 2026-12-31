/* Skipstone: music on the FM chip, effects on the Sound Blaster. */

#include <i86.h>
#include <retro/pcm_stream.h>
#include <retro/rad_player.h>
#define EFFECT_TABLE
#include "skip.h"

extern const uint8_t __far art_effects[];
extern const uint8_t __far art_tune[];

static uint8_t g_music;
static uint8_t g_by_hand;

/* by_hand is for the timing model: sound_tick() then plays the music from the
 * main loop, so that its cost is counted. */
uint16_t sound_start(uint8_t quiet, uint8_t by_hand)
{
    g_by_hand = by_hand;
    if (quiet) return 0;
    retro_pcm_init();
    if (retro_rad_init(0x388) != RAD_OK) return 0;
    if (retro_rad_use((uint8_t *)art_tune, TUNE_BYTES, 0) != RAD_OK) {
        retro_rad_shutdown();
        return 0;
    }
    g_music = 1;
    retro_rad_set_looping(1);
    retro_rad_play();
    return retro_rad_get_hertz();
}

void sound_stop(void)
{
    if (g_music) {
        retro_rad_stop();
        retro_rad_shutdown();
    }
    retro_pcm_shutdown();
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
        1, 1, 1, 2, 2, 4, 7, 6, 2, 5, 8, 6
    };

    retro_pcm_play(art_effects + effect_table[number].offset,
                   effect_table[number].length, priority[number]);
}

void music(uint8_t order)
{
    if (!g_music) return;
    _disable();
    retro_rad_set_position(order, 0);
    _enable();
}
