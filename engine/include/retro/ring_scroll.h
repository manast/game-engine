/**
 * @file ring_scroll.h
 * @brief Endless horizontal hardware scroll with a clean background copy
 *
 * Scrolling right by one byte column moves the display start by one byte. The
 * two pages and a third, hidden copy of the background all drift together
 * through the 64 KB of VRAM and wrap at its end, so nothing is ever moved
 * back and no mirrored buffer is needed. One column per four pixels is
 * streamed from RAM.
 *
 * The hidden copy ("master") never has sprites on it. Restoring the
 * background is a latch copy from the master, four pixels per byte, and
 * sprites need no background save at all. A grid of 16x4 pixel cells records
 * what was drawn on each page, so overlapping sprites are restored once.
 *
 * Only the first backed_rows rows have a master. The rows below come from
 * system RAM with modex_draw_lines(): redraw them on every frame, or, where
 * they mostly drift along with the scroll, only the cells in `stale`.
 *
 *   every frame:
 *     retro_ring_scroll(&ring, scroll_x);        moves, streams, cleans
 *     modex_draw_lines(lines, 0, 92, RETRO_RING_LINES(&ring, 108), 84);
 *     retro_ring_add(&ring, sprite, x, y);       any number of times
 *     retro_ring_draw(&ring);
 *     retro_ring_flip(&ring);
 */

#ifndef RETRO_RING_SCROLL_H
#define RETRO_RING_SCROLL_H

#include <stdint.h>
#include <retro/compiled_sprite.h>

/** Row length: 80 visible bytes, one for panning, one left, two right. */
#define RETRO_RING_STRIDE    84
#define RETRO_RING_MAX_ROWS  200
#define RETRO_RING_CELL_ROWS 4
#define RETRO_RING_ALL_CELLS 0x1FFFFFUL
#define RETRO_RING_MAX_BANDS (RETRO_RING_MAX_ROWS / RETRO_RING_CELL_ROWS)

/** Address of the leftmost visible byte of a row on the hidden page. */
#define RETRO_RING_ADDRESS(ring, row) \
    ((uint16_t)((ring)->page + 1 + (uint16_t)(row) * RETRO_RING_STRIDE))

/** Where modex_draw_lines() draws a row: that address, rounded down to a
 *  dword. Lines start `lead` pixels before the left edge of the screen. */
#define RETRO_RING_LINES(ring, row) \
    ((uint16_t)(RETRO_RING_ADDRESS(ring, row) & ~3U))

/** Repeating planar picture that feeds the scroll. Rows may span segments. */
typedef struct {
    const uint8_t __far * __far *rows;  /**< Plane 0 of each row */
    uint16_t columns;                   /**< Width in bytes per plane, which
                                             is also the plane pitch */
} retro_ring_source_t;

/* ring_scroll.asm knows this layout. */
typedef struct {
    retro_ring_source_t source;
    uint8_t backed_rows;            /**< Multiple of 4 */
    uint8_t rows;
    uint8_t hidden;                 /**< Page being drawn, 0 or 1 */
    uint8_t pan;                    /**< Fine scroll, 0-3 */
    uint16_t page;                  /**< Hidden page, one byte left of view */
    uint16_t source_column;         /**< Source column at the left margin */
    uint16_t origin;                /**< Total drift in bytes, wraps */
    uint32_t column;                /**< Scroll position in bytes */
    uint16_t page_origin[2];
    uint16_t page_base[2];
    uint16_t master_base;
    /* Sprite list and clipping, all in screen pixels. */
    retro_draw_list_t list;
    uint16_t left;                  /**< pan + 4: screen to page pixels */
    uint16_t dirty_offset;          /**< Of dirty[hidden] in its segment */
    int16_t clip_top;
    int16_t clip_bottom;
    uint32_t dirty[2][RETRO_RING_MAX_BANDS];
    uint8_t lead;                   /**< Pixels from a line's start to the
                                         left edge of the screen, 0-15 */
    uint8_t planes_ahead;           /**< Of the next column, in the master */
    /** Per band of 4 rows below backed_rows: line cells on the hidden page
     *  that hold old sprites or have just scrolled in. */
    uint32_t stale[RETRO_RING_MAX_BANDS];
} retro_ring_t;

/**
 * Set up both pages and the master. The mode must use RETRO_RING_STRIDE.
 * list_memory holds RETRO_DRAW_LIST_BYTES(capacity) bytes.
 */
void retro_ring_init(retro_ring_t *ring, const retro_ring_source_t *source,
                     uint8_t backed_rows, uint8_t rows,
                     void __far *list_memory, uint16_t capacity);

/**
 * Move to scroll_x pixels and make the hidden page clean there. Positions may
 * only grow, by less than 80 pixels per frame.
 */
void retro_ring_scroll(retro_ring_t *ring, uint32_t scroll_x);

/**
 * Queue a sprite at a screen position. It is clipped to the screen and to
 * clip_top / clip_bottom.
 *
 * @return 1 when some of it is visible
 */
int retro_ring_add(retro_ring_t *ring,
                   const retro_compiled_sprite_t __far *sprite,
                   int16_t x, int16_t y);

/** Draw the queued sprites and empty the queue. */
void retro_ring_draw(retro_ring_t *ring);

/** Show the hidden page. Returns at the start of the vertical retrace. */
void retro_ring_flip(retro_ring_t *ring);

/**
 * The same in two steps, for programs with a music interrupt.
 *
 * The retrace signal is on for only two scan lines, 64 microseconds. A longer
 * interrupt can hide it, and then retro_ring_flip takes a whole frame more.
 * Holding the interrupt back makes the music uneven. Instead, queue the flip,
 * wait for the signal or for a clock that says the retrace has passed, and
 * finish the flip. The page itself changes on time in both cases.
 */
void retro_ring_queue_flip(retro_ring_t *ring);
void retro_ring_finish_flip(retro_ring_t *ring);

/* Write Mode 1 (latch copies) or 0, with all planes enabled. */
void modex_ring_latch_mode(uint16_t on);

/* Latch copies in Write Mode 1 and column upload in Write Mode 0. */
void modex_ring_copy_cells(const uint32_t __far *dirty, uint16_t bands,
                           uint16_t dest, uint16_t src, uint16_t stride);
void modex_ring_copy_columns(uint16_t dest, uint16_t src, uint16_t columns,
                             uint16_t rows, uint16_t stride);
void modex_ring_upload_column(const uint8_t __far * __far *row_table,
                              uint16_t rows, uint16_t source_column,
                              uint16_t plane_pitch, uint16_t dest,
                              uint16_t stride, uint16_t plane,
                              uint16_t planes);
void modex_ring_start(uint16_t start);
void modex_ring_pan(uint16_t pan);

#ifdef __WATCOMC__
#pragma aux retro_ring_add parm caller [] value [ax] \
    modify [ax bx cx dx si di es]
#pragma aux modex_ring_copy_cells parm caller [] \
    modify [ax bx cx dx si di es]
#pragma aux modex_ring_copy_columns parm caller [] \
    modify [ax bx cx dx si di es]
#pragma aux modex_ring_upload_column parm caller [] \
    modify [ax bx cx dx si di es]
#pragma aux modex_ring_latch_mode parm caller [] modify [ax dx]
#pragma aux modex_ring_start parm caller [] modify [ax bx dx]
#pragma aux modex_ring_pan parm caller [] modify [ax dx]
#endif

#endif /* RETRO_RING_SCROLL_H */
