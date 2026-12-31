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

#define SKY_ROWS_EACH 500           /* rows in each sky entry but the last */

typedef struct {
    uint16_t id;                    /* 0xFFFF after the last one */
    uint8_t width, height;
    int8_t origin_x, origin_y;
    uint16_t shape;
} picture_t;

sprite_t __far g_sprites[ART_SPRITE_COUNT];
uint16_t __far *g_shapes;
uint8_t __far *g_lake;
const uint8_t __far *g_effects;
const scene_t __far *g_scene;
const uint8_t __far * __far g_sky_rows[ART_CHUNKS * ART_SKY_ROWS];

static retro_pack_t g_pack;
static retro_pack_entry_t __far g_entries[PACK_ENTRIES];
static retro_sprite_pool_t g_shared, g_foes;
static uint16_t g_room;
static uint8_t __far *g_skies[SKIES_MOST];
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
    g_shapes = (uint16_t __far *)take(SHAPE_WORDS * 2UL);
    return g_lake && g_shapes &&
           retro_pack_open(&g_pack, program, g_entries, PACK_ENTRIES) &&
           g_pack.count == PACK_ENTRIES;
}

int shared_load(void)
{
    lend_lake(SHEET_ROOM);
    g_effects = (const uint8_t __far *)load_block(PACK_SHARED);
    return g_effects &&
           retro_pack_load(&g_pack, PACK_SHARED + 1, g_shapes + 1) &&
           load_sheets(&g_shared, PACK_SHARED + 2, PACK_SHARED_SHEETS);
}

static void stage_free(void)
{
    uint16_t i;

    /* The other way round than they came, so that the memory is whole again. */
    for (i = 0; i < ART_SPRITE_COUNT; i++) {
        uint8_t k;
        for (k = 0; g_sprites[i].code && k < g_foes.block_count; k++) {
            if (FP_SEG(g_sprites[i].code) == FP_SEG(g_foes.blocks[k])) {
                g_sprites[i].code = 0;
            }
        }
    }
    retro_sprite_pool_free(&g_foes);
    free_block(g_scene);
    g_scene = 0;
    for (i = SKIES_MOST; i--;) {
        free_block(g_skies[i]);
        g_skies[i] = 0;
    }
    g_stage = 0;
}

/* The table at the end of the scene says which row of the sky each row of a chunk
 * is. It becomes pointers, and its memory is given back. */
static void find_sky_rows(uint16_t scene_bytes)
{
    uint16_t kept = scene_bytes - ART_CHUNKS * ART_SKY_ROWS * 2;
    const uint16_t __far *number =
        (const uint16_t __far *)((const uint8_t __far *)g_scene + kept);
    uint16_t i;
    unsigned most;

    for (i = 0; i < ART_CHUNKS * ART_SKY_ROWS; i++) {
        g_sky_rows[i] = g_skies[number[i] / SKY_ROWS_EACH] +
                        number[i] % SKY_ROWS_EACH * CHUNK_WIDTH;
    }
    _dos_setblock((kept + 15) >> 4, FP_SEG(g_scene), &most);
}

static int load_all(uint8_t stage)
{
    uint8_t skies = pack_stages[stage - 1].skies, i;
    uint16_t entry = pack_stages[stage - 1].first;

    for (i = 0; i < skies; i++) {
        uint8_t __far *sky = (uint8_t __far *)load_block(entry);
        if (!sky) return 0;
        g_skies[i] = sky;
        retro_planar_rows(sky, CHUNK_WIDTH, g_entries[entry++].size / CHUNK_WIDTH);
    }
    g_scene = (const scene_t __far *)load_block(entry);
    if (!g_scene ||
        !retro_pack_load(&g_pack, entry + 1, g_shapes + ART_SHARED_SHAPES)) return 0;
    find_sky_rows(g_entries[entry].size);
    /* The old tune plays on until all is there. The new one waits where the
     * sheets have been. */
    return load_sheets(&g_foes, entry + 2, pack_stages[stage - 1].sheets) &&
           retro_pack_load(&g_pack, entry + 2 + pack_stages[stage - 1].sheets,
                           g_lake);
}

uint8_t stage_load(uint8_t stage)
{
    uint16_t tune = pack_stages[stage - 1].first + pack_stages[stage - 1].skies +
                    2 + pack_stages[stage - 1].sheets;
    int ready;

    if (stage == g_stage) return 1;
    sound_quiet();
    stage_free();
    lend_lake(SHEET_ROOM);
    ready = load_all(stage);
    g_room = 0;
    if (!ready) {
        stage_free();
        return 0;
    }
    change_tune(g_lake, g_entries[tune].size);
    g_stage = stage;
    return 1;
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
