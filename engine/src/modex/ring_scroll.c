/**
 * @file ring_scroll.c
 * @brief Endless hardware scroll with a clean background copy
 */

#include <conio.h>
#include <string.h>
#include <retro/ring_scroll.h>

#define PAGE_GAP RETRO_RING_STRIDE

static void mark_all(retro_ring_t *ring, uint8_t page)
{
    uint8_t band;

    for (band = 0; band < RETRO_RING_MAX_BANDS; band++) {
        ring->dirty[page][band] = RETRO_RING_ALL_CELLS;
    }
}

/* Upload planes of the column `at` bytes from the left margin. */
static void upload_planes(retro_ring_t *ring, uint16_t at, uint16_t plane,
                          uint16_t planes)
{
    uint16_t source = ring->source_column + at;

    while (source >= ring->source.columns) source -= ring->source.columns;
    modex_ring_upload_column(ring->source.rows, ring->backed_rows, source,
                             ring->source.columns,
                             ring->origin + ring->master_base + at,
                             RETRO_RING_STRIDE, plane, planes);
}

void retro_ring_init(retro_ring_t *ring, const retro_ring_source_t *source,
                     uint8_t backed_rows, uint8_t rows,
                     void __far *list_memory, uint16_t capacity)
{
    uint16_t at;

    memset(ring, 0, sizeof(*ring));
    ring->source = *source;
    ring->source_column = source->columns - 1;  /* the left margin */
    ring->backed_rows = backed_rows;
    ring->rows = rows;
    retro_draw_list_init(&ring->list, list_memory, capacity);
    ring->clip_bottom = rows;
    ring->page_base[1] = (uint16_t)rows * RETRO_RING_STRIDE + PAGE_GAP;
    ring->master_base = ring->page_base[1] * 2;
    ring->hidden = 1;
    ring->page = ring->page_base[1];
    for (at = 0; at < RETRO_RING_STRIDE; at++) upload_planes(ring, at, 0, 4);
    mark_all(ring, 0);
    mark_all(ring, 1);
}

static uint32_t shift_cells(uint32_t cells, int16_t left)
{
    return left < 0 ? cells >> -left : cells << left;
}

/* Rows without a master: find the dirty cells again after the page has moved
 * on, and add the columns at the right that have come into view. Line cells
 * lie on dword addresses, `first` bytes before the visible part. */
static void find_stale(retro_ring_t *ring, uint8_t page, uint16_t behind)
{
    uint8_t first = (uint8_t)((ring->page + 1) & 3);
    int16_t moved = (int16_t)first - 1 - (int16_t)behind;
    uint32_t added = 0;
    uint8_t band;

    ring->lead = first * 4 + ring->pan;
    if (behind >= RETRO_RING_STRIDE - 3) {
        added = RETRO_RING_ALL_CELLS;
    } else if (behind) {
        /* Bytes 1 to 81 of a row can be visible, so 82 and 83 may be old. */
        added = RETRO_RING_ALL_CELLS & ~0UL << ((82 + moved) >> 2);
    }
    for (band = ring->backed_rows / RETRO_RING_CELL_ROWS;
         band < ring->rows / RETRO_RING_CELL_ROWS; band++) {
        uint32_t old = ring->dirty[page][band];

        if (old) {
            old = shift_cells(old, moved >> 2) |
                  shift_cells(old, (moved + 3) >> 2);
        }
        ring->stale[band] = (old & RETRO_RING_ALL_CELLS) | added;
    }
}

void retro_ring_scroll(retro_ring_t *ring, uint32_t scroll_x)
{
    uint32_t column = scroll_x >> 2;
    uint16_t advance = (uint16_t)(column - ring->column);
    uint8_t page = ring->hidden;
    uint16_t at;
    uint16_t behind;
    uint16_t old_page;
    uint16_t to_master;

    ring->pan = (uint8_t)scroll_x & 3;
    ring->left = ring->pan + 4;
    ring->dirty_offset = (uint16_t)(unsigned long)ring->dirty[page];
    if (advance) {
        ring->column = column;
        ring->origin += advance;
        ring->source_column += advance;
        while (ring->source_column >= ring->source.columns) {
            ring->source_column -= ring->source.columns;
        }
        /* The first new column may be there already, or some planes of it. */
        for (at = RETRO_RING_STRIDE - advance; at < RETRO_RING_STRIDE; at++) {
            if (ring->planes_ahead < 4) {
                upload_planes(ring, at, ring->planes_ahead,
                              4 - ring->planes_ahead);
            }
            ring->planes_ahead = 0;
        }
    }
    /* Send one plane of the next column per frame, so that at one pixel per
     * frame every frame does the same work. */
    if (ring->planes_ahead < 4) {
        upload_planes(ring, RETRO_RING_STRIDE, ring->planes_ahead, 1);
        ring->planes_ahead++;
    }

    /* The page was last drawn `behind` bytes ago. Clean what was drawn there
     * at its old place, then add the columns that scrolled in since. */
    old_page = ring->page_origin[page] + ring->page_base[page];
    behind = ring->origin - ring->page_origin[page];
    to_master = ring->master_base - ring->page_base[page];
    ring->page_origin[page] = ring->origin;
    ring->page = ring->origin + ring->page_base[page];

    modex_ring_latch_mode(1);
    modex_ring_copy_cells(ring->dirty[page],
                          ring->backed_rows / RETRO_RING_CELL_ROWS,
                          old_page, old_page + to_master, RETRO_RING_STRIDE);
    if (behind) {
        uint16_t dest = ring->page + RETRO_RING_STRIDE - behind;
        modex_ring_copy_columns(dest, dest + to_master, behind,
                                ring->backed_rows, RETRO_RING_STRIDE);
    }
    modex_ring_latch_mode(0);
    find_stale(ring, page, behind);
    memset(ring->dirty[page], 0, sizeof(ring->dirty[page]));
    if (ring->rows > ring->backed_rows && ring->backed_rows) {
        /* The first line below may start two bytes early, which are the last
         * two of the row above. They are hidden now but not after a scroll. */
        ring->dirty[page][ring->backed_rows / RETRO_RING_CELL_ROWS - 1] =
            1UL << (RETRO_RING_STRIDE / 4 - 1);
    }
}

void retro_ring_draw(retro_ring_t *ring)
{
    modex_draw_list(&ring->list);
    retro_draw_list_clear(&ring->list);
}

void retro_ring_flip(retro_ring_t *ring)
{
    retro_ring_queue_flip(ring);
    while (!(inp(0x3DA) & 8)) {}
    retro_ring_finish_flip(ring);
}

void retro_ring_queue_flip(retro_ring_t *ring)
{
    modex_ring_start(ring->page + 1);
}

void retro_ring_finish_flip(retro_ring_t *ring)
{
    modex_ring_pan(ring->pan);
    ring->hidden ^= 1;
    ring->page = ring->page_origin[ring->hidden] +
                 ring->page_base[ring->hidden];
}
