/* Skipstone: what the parts of the program share. */

#ifndef SKIP_H
#define SKIP_H

#include <stdint.h>
#include "art.h"
#include "effects.h"
#include "tune.h"

#define ROWS          200
#define WATER_TOP     ART_SKY_ROWS
#define GROUND_TOP    (ART_SKY_ROWS + ART_WATER_ROWS)
#define SURFACE       148           /* where shots skip and splashes rise */
#define F(x)          ((x) * 16)    /* positions are 1/16 pixels */
#define SIN(a)        (art_sine[(uint8_t)(a)])

extern uint16_t g_time;             /* frames, for animation */
extern uint8_t g_full;              /* the last frame had no time left */

/* main.c: drawing, scenery and light */
void put(uint16_t sprite, int16_t x, int16_t y);
void put_text(uint8_t text, int16_t x, int16_t y);   /* x is its middle */
int16_t left_edge(uint16_t sprite);  /* from its x to its first column */
void cover(uint16_t sprite, int16_t x, int16_t y);
void cover_boss(uint8_t boss, int16_t x, int16_t y);
void clip_rows(int16_t top, int16_t bottom);
void set_time_of_day(uint8_t palette);

/* game.c */
void game_start(uint8_t demo, uint16_t clock);
void game_step(void);
void game_cover(void);
void game_draw(void);
uint16_t game_scene(void);          /* counts up along the stage */

/* sound.c */
uint16_t sound_start(uint8_t quiet, uint8_t by_hand);   /* timer rate or 0 */
void sound_stop(void);
void sound_frame(void);
void sound_tick(void);
void effect(uint8_t number);
void music(uint8_t order);

#endif
