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
#define STAGES        2
#define STAGE_SCENE   20000U        /* from here on a scene is in stage 2 */

extern uint8_t g_full;              /* the last frame had no time left */

/* main.c: drawing, scenery and light */
void put(uint16_t sprite, int16_t x, int16_t y);
void put_text(uint8_t text, int16_t x, int16_t y);   /* in large letters */
int16_t left_edge(uint16_t sprite);  /* from its x to its first column */
void cover(uint16_t sprite, int16_t x, int16_t y);
void cover_boss(uint8_t boss, int16_t x, int16_t y);
void clip_rows(int16_t top, int16_t bottom);
void set_time_of_day(uint8_t palette);
void blackout(uint8_t palette, uint8_t dim);    /* then the light comes up,
                                     * on dim scenery only half */

void lightning(void);               /* only if there is time for it */
void storm(uint8_t on);             /* a high sea */
void fail(void);                    /* ends the program: no more memory */

/* the loader: 0 if it fails. The screen must be black. */
uint8_t stage_load(uint8_t stage);

/* game.c */
enum { G_SKIP, G_FAN, G_LANCE, G_HOMING, G_SHIELD, G_POD, GIFTS };
#define WEAPONS  (G_HOMING + 1)

void game_start(uint8_t demo, uint16_t clock);
void game_step(void);
void game_cover(void);
void game_draw(void);
uint16_t game_scene(void);          /* counts up along the stage */
uint8_t game_boss(void);

/* A clear sky for the title screens, where front.c leads the ship. */
void game_front(uint8_t ship);
extern struct script { int16_t x, y; uint8_t fire; } g_script;
void game_weapon(uint8_t weapon);
void game_enemy(uint8_t kind, uint8_t y);
void game_gift(uint8_t kind, int16_t x, int16_t y);
int16_t game_gift_y(int16_t otherwise);     /* its height if there is one */

/* front.c */
void front_start(uint8_t demo);     /* 0 for the title */
uint8_t front_step(void);           /* 0 ends the program */
void front_draw(void);
uint8_t front_game(void);           /* no title screen */
void front_over(uint32_t score);
int16_t put_string(const char *text, int16_t x, int16_t y, uint8_t middle);
void put_number(uint32_t number, int16_t right, int16_t y);

/* sound.c */
uint16_t sound_start(uint8_t quiet, uint8_t by_hand);   /* timer rate or 0 */
void sound_stop(void);
void sound_frame(void);
void sound_tick(void);
void effect(uint8_t number);
void music(uint8_t order);

#endif
