/**
 * @file ring_scroll.c
 * @brief Endless hardware scroll with a clean background copy
 */

#include <string.h>
#include <retro/ring_scroll.h>

#define PAGE_GAP RETRO_RING_STRIDE

static void mark_all(retro_ring_t *ring, uint8_t page)
{
    uint8_t band;

    for (band = 0; band < RETRO_RING_MAX_BANDS; band++) {
        ring->dirty[page][band] = 0x1FFFFFUL;
    }
}

static void upload_columns(retro_ring_t *ring, uint16_t first,
                           uint16_t count)
{
    uint16_t source = ring->source_column + first;
    uint16_t dest = ring->origin + ring->master_base + first;

    while (count--) {
        while (source >= ring->source.columns) source -= ring->source.columns;
        modex_ring_upload_column(ring->source.rows, ring->backed_rows,
                                 source++, ring->source.columns, dest++,
                                 RETRO_RING_STRIDE);
    }
}

void retro_ring_init(retro_ring_t *ring, const retro_ring_source_t *source,
                     uint8_t backed_rows, uint8_t rows,
                     retro_draw_item_t __far *items, uint16_t item_capacity)
{
    memset(ring, 0, sizeof(*ring));
    ring->source = *source;
    ring->source_column = source->columns - 1;  /* the left margin */
    ring->backed_rows = backed_rows;
    ring->rows = rows;
    ring->items = items;
    ring->item_capacity = item_capacity;
    ring->clip_bottom = rows;
    ring->page_base[1] = (uint16_t)rows * RETRO_RING_STRIDE + PAGE_GAP;
    ring->master_base = ring->page_base[1] * 2;
    ring->hidden = 1;
    ring->page = ring->page_base[1];
    upload_columns(ring, 0, RETRO_RING_STRIDE);
    mark_all(ring, 0);
    mark_all(ring, 1);
}

void retro_ring_scroll(retro_ring_t *ring, uint32_t scroll_x)
{
    uint32_t column = scroll_x >> 2;
    uint16_t advance = (uint16_t)(column - ring->column);
    uint8_t page = ring->hidden;
    uint16_t behind;
    uint16_t old_page;
    uint16_t to_master;

    ring->pan = (uint8_t)scroll_x & 3;
    if (advance) {
        ring->column = column;
        ring->origin += advance;
        ring->source_column += advance;
        while (ring->source_column >= ring->source.columns) {
            ring->source_column -= ring->source.columns;
        }
        upload_columns(ring, RETRO_RING_STRIDE - advance, advance);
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
    memset(ring->dirty[page], 0, sizeof(ring->dirty[page]));
}

void retro_ring_draw(retro_ring_t *ring)
{
    modex_draw_list(ring->items, ring->item_count);
    ring->item_count = 0;
}

void retro_ring_flip(retro_ring_t *ring)
{
    modex_ring_show(ring->page + 1, ring->pan);
    ring->hidden ^= 1;
    ring->page = ring->page_origin[ring->hidden] +
                 ring->page_base[ring->hidden];
}
