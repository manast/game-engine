/**
 * @file compiled_sprite.h
 * @brief Compiled sprites: pixels turned into 386 code at load time
 *
 * Every opaque run becomes a MOV of 4, 2 or 1 immediate bytes, so drawing
 * reads nothing, tests nothing and skips transparent pixels for free. One set
 * of four plane routines serves all four X offsets: an offset only changes
 * which routine is used for which plane.
 *
 * Source pixels use the engine's RAM sprite layout. Each row holds plane 0,
 * then plane 1, 2 and 3, with (width + 3) / 4 bytes per plane. Color 0 is
 * transparent. Any width up to 252 and height up to 255 works.
 *
 * The compiled object is one block: this header, then the code. Entry points
 * are offsets in the block's own segment, so an object must not cross a
 * 64 KB segment end. retro_compile_sprite() refuses to do that.
 *
 *   retro_sprite_pool_t pool;
 *   retro_sprite_pool_init(&pool, 0xF000);
 *   retro_compiled_sprite_t __far *ship =
 *       retro_sprite_pool_compile(&pool, pixels, 16, 16, SCREEN_STRIDE);
 *
 * To save memory, set `pixels` of a compiled sprite to a null pointer and drop
 * the source. The draw list then takes clipped sprites from the code itself, at
 * about the same speed.
 *
 * The stride is part of the code: a sprite compiled for one stride cannot be
 * drawn on a screen with another.
 */

#ifndef RETRO_COMPILED_SPRITE_H
#define RETRO_COMPILED_SPRITE_H

#include <stdint.h>
#include <retro/sprite_batch.h>

#if !defined(__WATCOMC__) && !defined(__far)
#define __far
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint16_t entry[4];              /**< Code offset per source plane */
    const uint8_t __far *pixels;    /**< Source, kept for clipped drawing */
    uint16_t stride;                /**< Screen stride baked into the code */
    uint16_t size;                  /**< Header plus code, in bytes */
    uint8_t row_bytes;              /**< Bytes per plane and row */
    uint8_t height;
} retro_compiled_sprite_t;

/**
 * Compile a sprite into dst.
 *
 * @return Bytes used (always even), or 0 when it does not fit
 */
uint16_t retro_compile_sprite(void __far *dst, uint16_t dst_size,
                              const uint8_t __far *pixels,
                              uint8_t width, uint8_t height,
                              uint16_t stride);

/** Growing store for compiled sprites, made of DOS memory blocks. */
#define RETRO_SPRITE_POOL_BLOCKS 16
typedef struct {
    uint8_t __far *blocks[RETRO_SPRITE_POOL_BLOCKS];
    uint16_t block_size;
    uint16_t used;                  /**< Bytes used in the newest block */
    uint8_t block_count;
} retro_sprite_pool_t;

void retro_sprite_pool_init(retro_sprite_pool_t *pool, uint16_t block_size);

/** Compile into the pool. Returns a null pointer when memory runs out. */
retro_compiled_sprite_t __far *retro_sprite_pool_compile(
    retro_sprite_pool_t *pool, const uint8_t __far *pixels,
    uint8_t width, uint8_t height, uint16_t stride);

/**
 * Give the unused end of the newest block back to DOS. The pool does this by
 * itself when it moves on to another block.
 */
void retro_sprite_pool_trim(retro_sprite_pool_t *pool);

void retro_sprite_pool_free(retro_sprite_pool_t *pool);

/*----------------------------------------------------------------------------
 * Draw list: any number of sprites of any size, drawn back to front with four
 * Map Mask writes in total.
 *
 * There is one chain of links per plane: destination, then the far address of
 * the code. Drawing points SS:SP at a chain. Every compiled sprite ends with
 * POP DI and RETF, so it goes straight to the next one and there is no loop
 * and no call. Interrupts push below SP, over links that are already used,
 * and the slack in front of the first chain gives them room at the start.
 *
 * So an interrupt handler can run with SS outside DGROUP. Compile handlers and
 * all they call with -zu (build/toolchain.mk does), or they look for their
 * variables in the draw list. They must also fit in RETRO_DRAW_LIST_SLACK.
 *--------------------------------------------------------------------------*/

#define RETRO_DRAW_LINK_BYTES  6
#define RETRO_DRAW_CLIP_BYTES  12       /* per sprite, used when clipped */
#define RETRO_DRAW_LIST_SLACK  1024

/** Memory for a list of up to `capacity` sprites. Must stay below 64 KB. */
#define RETRO_DRAW_LIST_BYTES(capacity) \
    (RETRO_DRAW_LIST_SLACK + 1 + \
     ((capacity) + 1) * 4 * RETRO_DRAW_LINK_BYTES + \
     (capacity) * RETRO_DRAW_CLIP_BYTES)

/* draw_list.inc knows this layout. */
typedef struct {
    uint16_t first;                 /**< Offset of the chain of plane 0 */
    uint16_t segment;
    uint16_t pitch;                 /**< Bytes from one chain to the next */
    uint16_t capacity;
    uint16_t count;
    uint16_t next;                  /**< Next free link of plane 0 */
} retro_draw_list_t;

void retro_draw_list_clear(retro_draw_list_t *list);

void retro_draw_list_init(retro_draw_list_t *list, void __far *memory,
                          uint16_t capacity);

/**
 * Append a sprite that is completely visible.
 *
 * @param dest_vram Address of the byte that holds the left edge
 * @param x_offset  Pixel offset inside that byte, 0-3
 * @return 0 when the list is full
 */
int retro_draw_list_add(retro_draw_list_t *list,
                        const retro_compiled_sprite_t __far *sprite,
                        uint16_t dest_vram, uint16_t x_offset);

/** True when `rows` rows from address `dest` run past the end of VRAM. */
#define RETRO_VRAM_WRAPS(dest, rows, stride) \
    ((uint16_t)((dest) + (uint16_t)(rows) * (stride)) < (uint16_t)(dest))

/** Draw a list in Write Mode 0. Leaves all planes enabled, keeps the list. */
void modex_draw_list(const retro_draw_list_t *list);

#ifdef __WATCOMC__
#pragma aux retro_draw_list_add parm caller [] value [ax] \
    modify [ax bx cx dx si di es]
#pragma aux modex_draw_list parm caller [] modify [ax bx cx dx si di es]
#endif

/**
 * One plane of a batch run. The sprite pointer of each descriptor is a
 * retro_compiled_sprite_t, and the caller has selected the plane.
 */
void modex_batch_draw_compiled_one_plane(
    const retro_batch_draw_ram_precise_desc_t __far *descriptors,
    uint16_t count, uint16_t plane);

#ifdef __WATCOMC__
#pragma aux modex_batch_draw_compiled_one_plane parm caller [] \
    modify [ax bx cx dx si di es]
#endif

#ifdef __cplusplus
}
#endif

#endif /* RETRO_COMPILED_SPRITE_H */
