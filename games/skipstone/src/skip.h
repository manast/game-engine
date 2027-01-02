/* Skipstone: what the parts of the program share. */

#ifndef SKIP_H
#define SKIP_H

#include <stdint.h>
#include "art.h"
#include "effects.h"
#include "tune.h"
#include "packed.h"
#include <retro/compiled_sprite.h>

#define ROWS          200
#define WATER_TOP     ART_SKY_ROWS
#define GROUND_TOP    (ART_SKY_ROWS + ART_WATER_ROWS)
#define SURFACE       148           /* where shots skip and splashes rise */
#define F(x)          ((x) * 16)    /* positions are 1/16 pixels */
#define SIN(a)        (art_sine[(uint8_t)(a)])

extern uint16_t g_time;             /* frames, for animation */
#define STAGE_SCENE   10500U        /* from here on a scene is in stage 2, from
                                     * twice as much on in stage 3 and so on */

extern uint8_t g_heavy;             /* there is no time for the ship's mirror */
extern uint8_t g_full;              /* the last frame had no time left */

#define CHUNK_WIDTH   (ART_CHUNK_BYTES * 4)

/* The lake is drawn from RAM: a loop of 512 pixels, filled one column per frame
 * ahead of the view from the sky that it mirrors. Loading borrows this memory. */
#define LAKE_WIDTH    512
#define LAKE_PITCH    (LAKE_WIDTH / 4 + ART_LINE_EXTRA)
#define LAKE_AHEAD    384
#define LAKE_BYTES    (ART_WATER_ROWS * 4U * LAKE_PITCH)

/* stage.c: everything that comes from the packed end of the program file */
typedef struct {
    retro_compiled_sprite_t __far *code;    /* null when it is not loaded */
    int8_t origin_x, origin_y;
    uint16_t shape;                         /* in g_shapes, 0 for none */
} sprite_t;

typedef struct { uint16_t shape; uint8_t origin_x, origin_y, width; } cover_t;

/* make_art.py writes it. The water tables must start on a paragraph. */
typedef struct {
    uint8_t water[ART_WATER_BYTES];
    uint16_t ground_rows[ART_GROUND_MOST];      /* their lengths */
    uint8_t mirror_rows[ART_WATER_ROWS];
    cover_t covers[BOSS_COUNT];     /* for all parts of a boss together */
    uint8_t ground_count;           /* rows; if not all fit, they heave */
    uint8_t palettes;
    uint8_t colors[1];              /* 768 bytes for each, then the ground, then
                                     * the sky rows, which are not kept */
} scene_t;

extern sprite_t __far g_sprites[ART_SPRITE_COUNT];
extern uint16_t __far *g_shapes;
extern uint8_t __far *g_lake;
extern const uint8_t __far *g_effects;
extern const scene_t __far *g_scene;
extern const uint8_t __far * __far g_sky_rows[ART_CHUNKS * ART_SKY_ROWS];

int pack_open(const char *program);
void pack_close(void);
int shared_load(void);

/* The picture for the start, into the visible page. Its 768 palette bytes go to
 * `palette`, which should be black on the screen until the light comes up. Uses
 * the lake, so it is for the time before the first stage. Returns 0 when the
 * disk cannot be read. */
uint8_t label_show(uint8_t *palette);

/* Stages count from 1. Reads one from the disk, which takes seconds on a
 * diskette: call it while the picture stands still. The screen keeps its picture
 * and colors, and the old tune plays on. Afterwards the new tune starts, and
 * stage_enter() must follow, which turns the screen black and draws the new
 * scenery there. blackout() then brings the light. Returns 0 when the disk or
 * the memory fails. Then no stage is loaded: try again, or leave the program,
 * but do not draw a frame. */
uint8_t stage_load(uint8_t stage);
void stage_enter(void);

/* main.c: drawing, scenery and light */
void change_tune(const uint8_t __far *tune, uint16_t bytes);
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
enum { STILL, HIGH_SEA, LAVA, MIRROR };
void set_lake(uint8_t kind);        /* how it moves; lightning needs one
                                     * that is not STILL */
void fail(void);                    /* ends the program: no memory or no disk */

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

/* label.c: the opening screen. Load the game between the two. A key skips it. */
void label_open(void);
void label_close(void);

/* front.c */
void front_start(uint8_t demo);     /* 0 for the title */
uint8_t front_step(void);           /* 0 ends the program */
void front_draw(void);
uint8_t front_game(void);           /* no title screen */
void front_over(uint32_t score);
int16_t put_string(const char *text, int16_t x, int16_t y, uint8_t middle);
void put_number(uint32_t number, int16_t right, int16_t y);

/* sound.c */
void sound_start(uint8_t quiet, uint8_t by_hand);
uint16_t sound_tune(const uint8_t __far *tune, uint16_t bytes); /* timer rate or 0 */
void sound_quiet(void);             /* before a time without sound_frame() */
void sound_stop(void);
void sound_frame(void);
void sound_tick(void);
void effect(uint8_t number);
void music(uint8_t order);

#endif
