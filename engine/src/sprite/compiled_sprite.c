/**
 * @file compiled_sprite.c
 * @brief Compiled sprite code generator
 *
 * Generated routines run with DS = A000h and DI = destination and change only
 * DI. DS:DI needs no segment prefix, which saves a byte and a 486 clock per
 * write. They end with POP DI and RETF, so each one loads the destination of
 * the next sprite and jumps there: see the draw list.
 */

#include <retro/compiled_sprite.h>
#include <stddef.h>
#ifdef __WATCOMC__
#include <dos.h>
#include <i86.h>

/* Blocks come straight from DOS: the far heap rounds them up by up to 16 KB. */
static uint8_t __far *block_alloc(uint16_t size)
{
    unsigned segment;

    if (_dos_allocmem((size + 15) >> 4, &segment) != 0) return NULL;
    return (uint8_t __far *)MK_FP(segment, 0);
}

static void block_free(uint8_t __far *block)
{
    _dos_freemem(FP_SEG(block));
}

static void block_shrink(uint8_t __far *block, uint16_t size)
{
    unsigned most;
    _dos_setblock((size + 15) >> 4, FP_SEG(block), &most);
}
#else
#include <stdlib.h>
#define block_alloc(size) ((uint8_t *)malloc(size))
#define block_free free
#define block_shrink(block, size) ((void)(block))
#endif

/* Longest write (66 C7 85 disp16 imm32) plus ADD DI, imm16, POP DI, RETF. */
#define MAX_WRITE_BYTES 9
#define MAX_TAIL_BYTES  6

/* Moving DI costs 4 bytes and saves one per write that then fits disp8. */
#define REBASE_MIN_WRITES 5

static uint8_t opaque_run(const uint8_t __far *p, uint8_t left)
{
    uint8_t n = 0;

    while (n < left && n < 4 && p[n] != 0) n++;
    return n == 3 ? 2 : n;
}

/* Count the writes, from (row, col) on, that end within `limit`. */
static uint8_t writes_until(const uint8_t __far *plane, uint8_t row_bytes,
                            uint8_t height, uint8_t row, uint8_t col,
                            uint16_t stride, uint16_t limit)
{
    uint16_t at = row * stride;
    uint16_t pitch = (uint16_t)row_bytes * 4;
    uint8_t count = 0;

    while (row < height) {
        while (col < row_bytes) {
            uint8_t n;
            if (at + col > limit) return count;
            n = opaque_run(plane + col, (uint8_t)(row_bytes - col));
            if (n) {
                if (++count >= REBASE_MIN_WRITES) return count;
                col += n;
            } else {
                col++;
            }
        }
        col = 0;
        row++;
        at += stride;
        plane += pitch;
    }
    return count;
}

static uint8_t __far *compile_plane(uint8_t __far *out,
                                    const uint8_t __far *end,
                                    const uint8_t __far *plane,
                                    uint8_t row_bytes, uint8_t height,
                                    uint16_t stride)
{
    uint16_t pitch = (uint16_t)row_bytes * 4;
    uint16_t at = 0;
    uint16_t base = 0;
    uint8_t row;

    for (row = 0; row < height; row++) {
        uint8_t col = 0;
        while (col < row_bytes) {
            uint8_t n = opaque_run(plane + col, (uint8_t)(row_bytes - col));
            uint16_t disp;
            uint8_t i;

            if (n == 0) {
                col++;
                continue;
            }
            if ((uint16_t)(end - out) < MAX_WRITE_BYTES + MAX_TAIL_BYTES) {
                return NULL;
            }

            disp = at + col - base;
            if ((int16_t)disp > 127 &&
                writes_until(plane, row_bytes, height, row, col, stride,
                             at + col + 255) >= REBASE_MIN_WRITES) {
                /* Put this write at -128 so the next 256 bytes fit disp8. */
                *out++ = 0x81;                      /* ADD DI, imm16 */
                *out++ = 0xC7;
                disp += 128;
                *out++ = (uint8_t)disp;
                *out++ = (uint8_t)(disp >> 8);
                base += disp;
                disp = (uint16_t)-128;
            }

            if (n == 4) *out++ = 0x66;
            *out++ = n == 1 ? 0xC6 : 0xC7;          /* MOV [DI+disp], imm */
            if (disp == 0) {
                *out++ = 0x05;
            } else if (disp < 128 || disp >= (uint16_t)-128) {
                *out++ = 0x45;
                *out++ = (uint8_t)disp;
            } else {
                *out++ = 0x85;
                *out++ = (uint8_t)disp;
                *out++ = (uint8_t)(disp >> 8);
            }
            for (i = 0; i < n; i++) *out++ = plane[col + i];
            col += n;
        }
        plane += pitch;
        at += stride;
    }
    *out++ = 0x5F;                                  /* POP DI */
    *out++ = 0xCB;                                  /* RETF */
    return out;
}

uint16_t retro_compile_sprite(void __far *dst, uint16_t dst_size,
                              const uint8_t __far *pixels,
                              uint8_t width, uint8_t height,
                              uint16_t stride)
{
    retro_compiled_sprite_t __far *sprite =
        (retro_compiled_sprite_t __far *)dst;
    uint8_t __far *start = (uint8_t __far *)dst;
    uint8_t __far *out = start + sizeof(*sprite);
    uint8_t row_bytes = (uint8_t)((width + 3) >> 2);
    uint8_t plane;

#ifdef __WATCOMC__
    if (dst_size > (uint16_t)-FP_OFF(dst) && FP_OFF(dst) != 0) {
        dst_size = (uint16_t)-FP_OFF(dst);
    }
#endif
    if (dst_size < sizeof(*sprite) + 12 || width == 0 || height == 0 ||
        width > 252) {
        return 0;
    }

    sprite->pixels = pixels;
    sprite->stride = stride;
    sprite->row_bytes = row_bytes;
    sprite->height = height;
    for (plane = 0; plane < 4; plane++) {
        if ((uint16_t)(out - start) + MAX_TAIL_BYTES > dst_size) return 0;
#ifdef __WATCOMC__
        sprite->entry[plane] = FP_OFF(out);
#else
        sprite->entry[plane] = (uint16_t)(out - start);
#endif
        out = compile_plane(out, start + dst_size,
                            pixels + (uint16_t)plane * row_bytes,
                            row_bytes, height, stride);
        if (out == NULL) return 0;
    }
    sprite->size = (uint16_t)((out - start + 1) & ~1);
    return sprite->size;
}

void retro_draw_list_init(retro_draw_list_t *list, void __far *memory,
                          uint16_t capacity)
{
#ifdef __WATCOMC__
    /* Words stay aligned, which matters for a list read as a stack. */
    list->first = (uint16_t)((FP_OFF(memory) + 1) & ~1) +
                  RETRO_DRAW_LIST_SLACK;
    list->segment = FP_SEG(memory);
#else
    (void)memory;
    list->first = 0;
    list->segment = 0;
#endif
    list->pitch = (capacity + 1) * RETRO_DRAW_LINK_BYTES;
    list->capacity = capacity;
    retro_draw_list_clear(list);
}

void retro_draw_list_clear(retro_draw_list_t *list)
{
    list->count = 0;
    list->next = list->first;
}

void retro_sprite_pool_init(retro_sprite_pool_t *pool, uint16_t block_size)
{
    pool->block_size = block_size;
    pool->used = 0;
    pool->block_count = 0;
}

void retro_sprite_pool_trim(retro_sprite_pool_t *pool)
{
    uint16_t size = pool->used;

    /* A block that is trimmed already must not grow again: `used` no longer
     * says how much of it there is. */
    if (pool->block_count == 0 || size >= pool->block_size) return;
    /* DOS works in paragraphs, so the block may stay a little larger. */
    block_shrink(pool->blocks[pool->block_count - 1], size);
    pool->used = pool->block_size;
}

retro_compiled_sprite_t __far *retro_sprite_pool_compile(
    retro_sprite_pool_t *pool, const uint8_t __far *pixels,
    uint8_t width, uint8_t height, uint16_t stride)
{
    uint8_t attempt;

    for (attempt = 0; attempt < 2; attempt++) {
        if (pool->used < pool->block_size && pool->block_count > 0) {
            uint8_t __far *at =
                pool->blocks[pool->block_count - 1] + pool->used;
            uint16_t size = retro_compile_sprite(
                at, pool->block_size - pool->used, pixels, width, height,
                stride);
            if (size) {
                pool->used += size;
                return (retro_compiled_sprite_t __far *)at;
            }
        }
        if (attempt == 0) {
            uint8_t __far *block;
            if (pool->block_count == RETRO_SPRITE_POOL_BLOCKS) break;
            retro_sprite_pool_trim(pool);
            block = block_alloc(pool->block_size);
            if (block == NULL) break;
            pool->blocks[pool->block_count++] = block;
            pool->used = 0;
        }
    }
    return NULL;
}

void retro_sprite_pool_free(retro_sprite_pool_t *pool)
{
    while (pool->block_count > 0) {
        block_free(pool->blocks[--pool->block_count]);
    }
    pool->used = 0;
}
