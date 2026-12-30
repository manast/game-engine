/**
 * @file ring_scroll.c
 * @brief Endless hardware scroll with a clean background copy
 */

#include <string.h>
#include <retro/ring_scroll.h>
#include <retro/modex.h>
#include <retro/modex_sprite_blit.h>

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

    modex_set_write_mode_1();
    modex_ring_copy_cells(ring->dirty[page],
                          ring->backed_rows / RETRO_RING_CELL_ROWS,
                          old_page, old_page + to_master, RETRO_RING_STRIDE);
    if (behind) {
        uint16_t dest = ring->page + RETRO_RING_STRIDE - behind;
        modex_ring_copy_columns(dest, dest + to_master, behind,
                                ring->backed_rows, RETRO_RING_STRIDE);
    }
    modex_restore_write_mode_0();
    memset(ring->dirty[page], 0, sizeof(ring->dirty[page]));
}

int retro_ring_add(retro_ring_t *ring,
                   const retro_compiled_sprite_t __far *sprite,
                   int16_t x, int16_t y)
{
    retro_draw_item_t __far *item;
    int16_t column;
    int16_t rows = sprite->height;
    int16_t cols = sprite->row_bytes;
    int16_t span;
    uint8_t skip_rows = 0;
    uint8_t skip_cols = 0;
    uint8_t clipped = 0;
    uint8_t x_offset;
    uint16_t dest;

    if (y < ring->clip_top) {
        skip_rows = (uint8_t)(ring->clip_top - y);
        rows -= ring->clip_top - y;
        y = ring->clip_top;
        clipped = 1;
    }
    if (y + rows > ring->clip_bottom) {
        rows = ring->clip_bottom - y;
        clipped = 1;
    }
    if (rows <= 0) return 0;

    /* From here on x counts from the left margin of the page. */
    x += 4 + ring->pan;
    x_offset = (uint8_t)x & 3;
    column = x >> 2;
    span = x_offset ? 1 : 0;
    if (column < 0) {
        skip_cols = (uint8_t)-column;
        cols += column;
        column = 0;
        clipped = 1;
    }
    if (column + cols + span > RETRO_RING_STRIDE) {
        cols = RETRO_RING_STRIDE - span - column;
        clipped = 1;
    }
    if (cols <= 0 || ring->item_count == ring->item_capacity) return 0;
    span += cols;

    dest = ring->page + (uint16_t)y * RETRO_RING_STRIDE + column;
    if (RETRO_VRAM_WRAPS(dest, rows, RETRO_RING_STRIDE)) clipped = 1;

    item = &ring->items[ring->item_count++];
    item->dest_vram = dest;
    item->x_offset = x_offset;
    item->clipped = clipped;
    item->sprite = sprite;
    if (clipped) {
        item->skip_cols = skip_cols;
        item->cols = (uint8_t)cols;
        item->skip_rows = skip_rows;
        item->rows = (uint8_t)rows;
    }

    if (y < ring->backed_rows) {
        static const uint32_t from[21] = {
            0x1FFFFFUL, 0x1FFFFEUL, 0x1FFFFCUL, 0x1FFFF8UL, 0x1FFFF0UL,
            0x1FFFE0UL, 0x1FFFC0UL, 0x1FFF80UL, 0x1FFF00UL, 0x1FFE00UL,
            0x1FFC00UL, 0x1FF800UL, 0x1FF000UL, 0x1FE000UL, 0x1FC000UL,
            0x1F8000UL, 0x1F0000UL, 0x1E0000UL, 0x1C0000UL, 0x180000UL,
            0x100000UL
        };
        uint32_t mask = from[(uint16_t)column >> 2];
        uint16_t last = (uint16_t)(column + span - 1) >> 2;
        int16_t end = y + rows;
        uint32_t *band = &ring->dirty[ring->hidden][(uint16_t)y >> 2];
        uint8_t bands;

        if (last < 20) mask &= ~from[last + 1];
        if (end > ring->backed_rows) end = ring->backed_rows;
        bands = (uint8_t)(((uint16_t)(end - 1) >> 2) -
                          ((uint16_t)y >> 2) + 1);
        do {
            *band++ |= mask;
        } while (--bands);
    }
    return 1;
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
