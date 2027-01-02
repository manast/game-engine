/* Skipstone: what comes from the packed end of the program file, and the memory
 * that it takes. The shared part stays for good. A stage takes the place of the
 * one before: its sky, scene, shapes, tune and sprites. */

#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <string.h>
#include <retro/modex.h>
#include <retro/pack.h>
#include <retro/ring_scroll.h>
#define PACK_TABLES
#include "skip.h"

/* While nothing moves, the memory of the lake is free: the sprites of one sheet,
 * then the work buffer of the unpacker. */
#define SHEET_ROOM  ((ART_SHEET_BYTES + 17U) & ~15U)
#define HALF_ROOM   32000U          /* the same for half a label */
#if LAKE_BYTES - SHEET_ROOM < RETRO_PACK_GOOD_WORK
#error The sheets are too large for fast reading from a diskette
#endif
#define SWELL_BYTES (256U * ART_WATER_ROWS)
#if LAKE_BYTES - SHEET_ROOM < SWELL_BYTES
#error The reel floor must leave room for the wave table
#endif

#define SKY_ROWS_EACH 500           /* rows in each sky entry but the last */

typedef struct {
    uint16_t id;                    /* 0xFFFF after the last one */
    uint8_t width, height;
    int8_t origin_x, origin_y;
    uint16_t shape;
} picture_t;

sprite_t __far g_sprites[SPRITE_COUNT];
uint16_t __far *g_shapes;
uint8_t __far *g_lake;
int8_t __far *g_swell;
const uint8_t __far *g_water;
const uint8_t __far *g_effects;
const scene_t __far *g_scene;
const uint8_t __far * __far g_mirror_rows[ART_CHUNKS * ART_WATER_ROWS];
uint16_t __far *g_strips;
uint8_t g_reach;

static retro_pack_t g_pack;
static retro_pack_entry_t __far g_entries[PACK_ENTRIES];
static retro_sprite_pool_t g_shared, g_foes;
static uint16_t g_room;
static uint8_t __far *g_skies[SKIES_MOST];
static uint8_t g_title_loaded;
static uint8_t g_stage;             /* its shapes and tune are in memory */

/* Memory from DOS, on a paragraph. Large arrays would make the program file
 * larger, with zeros. */
static void __far *take(uint32_t bytes)
{
    unsigned segment;

    if (_dos_allocmem((unsigned)((bytes + 15) >> 4), &segment)) return 0;
    return MK_FP(segment, 0);
}

static void free_block(const void __far *block)
{
    if (block) _dos_freemem(FP_SEG(block));
}

/* An entry in a DOS block of its own, or a null pointer. */
static void __far *load_block(uint16_t entry)
{
    void __far *block = take(g_entries[entry].size);

    if (block && !retro_pack_load(&g_pack, entry, block)) {
        free_block(block);
        block = 0;
    }
    return block;
}

static int load_sheet(retro_sprite_pool_t *pool, uint16_t entry)
{
    uint8_t __far *at = g_lake;

    if (!retro_pack_load(&g_pack, entry, g_lake)) return 0;
    for (;;) {
        const picture_t __far *p = (const picture_t __far *)at;
        sprite_t __far *s;
        if (p->id == 0xFFFF) return 1;
        s = g_sprites + p->id;
        at += sizeof(*p);
        retro_planar_rows(at, p->width, p->height);
        /* Near the end of the memory only a smaller block may fit. */
        while (!(s->code = retro_sprite_pool_compile(pool, at, p->width,
                                                     p->height, RETRO_RING_STRIDE))) {
            if (pool->block_size <= 0x1000) return 0;
            pool->block_size >>= 1;
        }
        s->code->pixels = 0;        /* clipped drawing reads the code too */
        s->origin_x = p->origin_x;
        s->origin_y = p->origin_y;
        s->shape = p->shape;
        at += p->width * (uint16_t)p->height;
    }
}

static int load_sheets(retro_sprite_pool_t *pool, uint16_t first, uint8_t count)
{
    retro_sprite_pool_init(pool, 0x4000);
    for (; count; count--) {
        if (!load_sheet(pool, first++)) return 0;
    }
    retro_sprite_pool_trim(pool);
    return 1;
}

/* The unpacker works behind the first `room` bytes of the lake. Until the lake is
 * used again, g_room says so, and what has been read ahead stays good. */
static void lend_lake(uint16_t room)
{
    if (room == g_room) return;
    g_room = room;
    retro_pack_begin(&g_pack, g_lake + room, LAKE_BYTES - room);
}

int pack_open(const char *program)
{
    g_lake = (uint8_t __far *)take(LAKE_BYTES);
    return g_lake &&
           retro_pack_open(&g_pack, program, g_entries, PACK_ENTRIES) &&
           g_pack.count == PACK_ENTRIES;
}

/* Start the FM timer while the logo and the first crossing load. The
 * resident RAD buffer owns the tune before the lake is lent out again. */
uint8_t load_title(void)
{
    lend_lake(HALF_ROOM);
    if (g_entries[PACK_TITLE].size > HALF_ROOM ||
        !retro_pack_load(&g_pack, PACK_TITLE, g_lake)) return 0;
    change_tune(g_lake, g_entries[PACK_TITLE].size);
    music(TUNE_TITLE);
    g_title_loaded = 1;
    return 1;
}

int shared_load(void)
{
    lend_lake(SHEET_ROOM);
    g_effects = (const uint8_t __far *)load_block(PACK_SHARED);
    if (!g_effects || !load_sheets(&g_shared, PACK_SHARED + 1, PACK_SHARED_SHEETS))
        return 0;
    /* Last permanent block. Each crossing can now resize its tail without
     * moving the shared shapes or changing any sprite's offset. */
    g_shapes = (uint16_t __far *)take(2UL * SHAPE_WORDS + SWELL_BYTES);
    return g_shapes && retro_pack_load(&g_pack, PACK_SHARED + 1 + PACK_SHARED_SHEETS,
                                       g_shapes + 1);
}

/* Call after stage_free, before allocating the new scenery. Reels use
 * pre-rendered water and can borrow the idle end of the lake instead. */
static int size_tables(uint16_t entry, uint8_t reel)
{
    uint16_t bytes = g_entries[entry].size;
    unsigned most;
    if (bytes > 2U * (SHAPE_WORDS - ART_SHARED_SHAPES)) return 0;
    bytes += ART_SHARED_SHAPES * 2U;
    g_swell = (int8_t __far *)(reel ? g_lake + SHEET_ROOM : (uint8_t __far *)g_shapes + bytes);
    if (!reel) bytes += SWELL_BYTES;
    return !_dos_setblock((bytes + 15U) >> 4, FP_SEG(g_shapes), &most);
}

static void stage_free(void)
{
    uint16_t i;

    /* The other way round than they came, so that the memory is whole again. */
    for (i = 0; i < SPRITE_COUNT; i++) {
        uint8_t k;
        for (k = 0; g_sprites[i].code && k < g_foes.block_count; k++) {
            if (FP_SEG(g_sprites[i].code) == FP_SEG(g_foes.blocks[k])) {
                g_sprites[i].code = 0;
            }
        }
    }
    retro_sprite_pool_free(&g_foes);
    /* The reel floor borrows the lake after the last sheet is compiled. */
    if (g_scene != (const scene_t __far *)g_lake) free_block(g_scene);
    g_scene = 0;
    free_block(g_water);
    g_water = 0;
    for (i = SKIES_MOST; i--;) {
        free_block(g_skies[i]);
        g_skies[i] = 0;
    }
    g_stage = 0;
    g_reach = 0;
}

/* Keep the strip offsets. Only the rows needed by the lake get RAM pointers. */
static void find_sky_rows(uint16_t scene_bytes)
{
    uint16_t kept = scene_bytes - ART_CHUNKS * ART_WATER_ROWS * 2;
    uint16_t __far *number = (uint16_t __far *)((uint8_t __far *)g_scene + kept);
    uint16_t i;
    unsigned most;

    g_strips = number - ART_CHUNKS * CHUNK_WIDTH;
    for (i = 0; i < ART_CHUNKS * ART_WATER_ROWS; i++) {
        g_mirror_rows[i] = g_skies[number[i] / SKY_ROWS_EACH] +
                           number[i] % SKY_ROWS_EACH * CHUNK_WIDTH;
    }
    _dos_setblock((kept + 15) >> 4, FP_SEG(g_scene), &most);
}

#include "dive_load.inc"

/* The late routes have one continuous skyline on both sides of the boss. */
uint8_t stage_linear(void)
{
    return g_reach || g_stage >= 5;
}

/* Between fights the lake is idle. Borrow it for the map and unpack the
 * new reflection rows directly over the old ones, leaving the tune, sprites,
 * water tables and lighting resident. The current page stays on display. */
static void load_reach(uint16_t entry)
{
    const uint16_t __far *numbers = (const uint16_t __far *)g_lake +
                                    REACH_CHUNKS * CHUNK_WIDTH;
    uint16_t rows = g_entries[entry].size / CHUNK_WIDTH;
    uint16_t i;

    if (g_entries[entry].size > g_entries[pack_stages[g_stage - 1].first].size ||
        g_entries[entry + 1].size != 2 * REACH_CHUNKS * (CHUNK_WIDTH + ART_WATER_ROWS) ||
        !retro_pack_load(&g_pack, entry, g_skies[0]) ||
        !retro_pack_load(&g_pack, entry + 1, g_lake)) fail();
    retro_planar_rows(g_skies[0], CHUNK_WIDTH, rows);
    _fmemcpy(g_strips, g_lake, 2 * REACH_CHUNKS * CHUNK_WIDTH);
    for (i = 0; i < REACH_CHUNKS * ART_WATER_ROWS; i++) {
        if (numbers[i] >= rows) fail();
        g_mirror_rows[i] = g_skies[0] + numbers[i] * CHUNK_WIDTH;
    }
}

/* The cache is outside the visible pages. Read the strips in disk order. */
uint16_t load_strips(void)
{
    uint8_t stage = g_stage - 1;
    uint16_t entry = pack_stages[stage].tiles;
    uint16_t at = SKY_TILE_BASE;
    uint8_t i, p, blocks = pack_stages[stage].blocks;

    lend_lake(SKY_TILE_BLOCK);
    if (g_reach) {
        sound_quiet();
        entry += blocks;
        blocks = pack_stages[stage].later;
        if (g_stage == 5) {
            /* The shafts use load_dive(). Only the two horizontal
             * passages come through here, including timed starts. */
            if (game_passage() == GALLERY) {
                entry = PACK_GALLERY;
                blocks = GALLERY_BLOCKS;
            } else entry += 2;   /* skip the lift tiles and map */
        }
        load_reach(entry);
        entry += 2;
    }
    for (i = 0; i < blocks; i++, entry++) {
        uint16_t bytes = g_entries[entry].size;
        uint16_t span = bytes / 4;
        if (!bytes || bytes > SKY_TILE_BLOCK || bytes % (4 * SKY_STEP) ||
            (uint32_t)at + span + SKY_STEP > 65536UL ||
            !retro_pack_load(&g_pack, entry, g_lake)) fail();
        for (p = 0; p < 4; p++) {
            outpw(0x3C4, (0x100U << p) | 2);
            _fmemcpy(MK_FP(0xA000, at), g_lake + p * span, span);
        }
        outpw(0x3C4, 0x0F02);
        at += span;
    }
    g_room = 0;
    return at - SKY_TILE_BASE;
}

static int load_all(uint8_t stage)
{
    uint8_t skies = pack_stages[stage - 1].skies, i;
    uint16_t entry = pack_stages[stage - 1].first;

    if (!size_tables(entry + skies + 2, 0)) return 0;
    for (i = 0; i < skies; i++) {
        uint8_t __far *sky = (uint8_t __far *)load_block(entry);
        if (!sky) return 0;
        g_skies[i] = sky;
        retro_planar_rows(sky, CHUNK_WIDTH, g_entries[entry++].size / CHUNK_WIDTH);
    }
    g_water = (const uint8_t __far *)load_block(entry++);
    if (!g_water) return 0;
    g_scene = (const scene_t __far *)load_block(entry);
    if (!g_scene ||
        !retro_pack_load(&g_pack, entry + 1, g_shapes + ART_SHARED_SHAPES)) return 0;
    find_sky_rows(g_entries[entry].size);
    return load_sheets(&g_foes, entry + 2, pack_stages[stage - 1].sheets);
}

uint8_t stage_load(uint8_t stage)
{
    uint16_t tune = pack_stages[stage - 1].tune;
    uint8_t keep = g_title_loaded && tune == PACK_TITLE;

    if (stage == g_stage && !g_reach) return 1;
    sound_quiet();
    stage_free();
    lend_lake(SHEET_ROOM);
    /* Let the previous music finish playing while the sheets are read. */
    if (!load_all(stage) || (!keep && !retro_pack_load(&g_pack, tune, g_lake))) {
        stage_free();
        return 0;
    }
    g_room = 0;
    if (!keep) change_tune(g_lake, g_entries[tune].size);
    g_title_loaded = 0;
    g_stage = stage;
    return 1;
}

/* Both halves of a boss reel share one sequential read. Borrow the
 * sky banks, tide table and stage sprite pool until the next real load.
 * The upper caption borrows the first dark row of the sky. */
const uint8_t __far *load_reel(uint8_t reel)
{
    uint16_t at = pack_reels[reel].first;
    uint8_t count = pack_reels[reel].sheets;
    uint16_t side, y;
    sound_quiet();
    stage_free();
    if (!size_tables(at + 2, 1)) fail();
    lend_lake(SHEET_ROOM);
    for (side = 0; side < 2; side++) {
        uint8_t __far *image = load_block(at++);
        if (!image) fail();
        g_skies[side] = image;
        retro_planar_rows(image, REEL_SKY, WATER_TOP - 20);
        for (y = 0; y < WATER_TOP; y++) {
            uint16_t row = y < 20 ? 0 : y - 20;
            g_mirror_rows[side * ROWS + y] = image + row * REEL_SKY;
        }
        image += REEL_SKY * (WATER_TOP - 20U);
        retro_planar_rows(image, REEL_WATER, ART_WATER_ROWS);
        for (y = 0; y < ART_WATER_ROWS; y++)
            g_mirror_rows[side * ROWS + WATER_TOP + y] = image + y * REEL_WATER;
    }
    if (!retro_pack_load(&g_pack, at++, g_shapes + ART_SHARED_SHAPES) ||
        !load_sheets(&g_foes, at, count)) fail();
    at += count;
    if (!retro_pack_load(&g_pack, at, g_lake)) fail();
    change_tune(g_lake, g_entries[at].size);
    music(TUNE_BOSS);
    if (g_entries[at+1].size > SHEET_ROOM ||
        !retro_pack_load(&g_pack, at+1, g_lake)) fail();
    g_scene = (const scene_t __far *)g_lake;
    g_room = 0;
    return g_scene->colors;
}

/* The last stage gives its memory to the panorama. Keep the resident
 * music and share the ordinary ring row table and stage cleanup. */
#if SKIES_MOST < 2 || ART_CHUNKS * ART_WATER_ROWS < 2 * ROWS
#error Reels require two picture blocks and two pointers per screen row
#endif
const uint8_t __far *load_ending(void)
{
    uint16_t half, y;

    sound_quiet();
    stage_free();
    lend_lake(SHEET_ROOM);
    if (!retro_pack_load(&g_pack, PACK_ENDING, g_swell)) fail();
    for (half = 0; half < 2; half++) {
        uint8_t __far *base = load_block(PACK_ENDING + 1 + half);
        if (!base) fail();
        g_skies[half] = base;
        retro_planar_rows(base, 512, ROWS / 2);
        for (y = 0; y < ROWS / 2; y++)
            g_mirror_rows[half * (ROWS / 2) + y] = base + y * 512U;
    }
    if (!load_sheets(&g_foes, PACK_ENDING + 3, 1)) fail();
    return (const uint8_t __far *)g_swell;
}

void pack_close(void)
{
    retro_pack_close(&g_pack);
    stage_free();
    retro_sprite_pool_free(&g_shared);
    free_block(g_effects);
    free_block(g_shapes);
    free_block(g_lake);
}

/* Half of the picture at a time is unpacked into the lake and copied. */
uint8_t label_show(uint8_t *palette)
{
    uint8_t half, plane, y;

    lend_lake(HALF_ROOM);
    if (!retro_pack_load(&g_pack, PACK_LABEL, palette)) return 0;
    for (half = 0; half < 2; half++) {
        if (!retro_pack_load(&g_pack, PACK_LABEL + 1 + half, g_lake)) return 0;
        retro_planar_rows(g_lake, 320, 100);
        for (plane = 0; plane < 4; plane++) {
            uint8_t __far *to = (uint8_t __far *)MK_FP(0xA000, 0) +
                half * 100U * RETRO_RING_STRIDE;
            const uint8_t __far *from = g_lake + plane * 80;
            outpw(0x3C4, 0x02 | 0x100U << plane);
            for (y = 0; y < 100; y++) {
                _fmemcpy(to, from, 80);
                to += RETRO_RING_STRIDE;
                from += 320;
            }
        }
    }
    outpw(0x3C4, 0x0F02);
    return 1;
}
