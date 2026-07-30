/**
 * @file pageflip_sprite.c
 * @brief Page-flip aware sprite state tracking for batch rendering
 *
 * Implements the per-page state management that eliminates repetitive
 * batch-add boilerplate in page-flipped games. Each function handles
 * the full pattern: flag calculation, clip-split detection, batch add,
 * and state update.
 */

#include <retro/pageflip_sprite.h>
#include <retro/sprite_batch.h>
#include <string.h>

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

void retro_pageflip_sprite_init(retro_pageflip_sprite_t *s,
                                 uint8_t RETRO_FAR *background_page0,
                                 uint8_t RETRO_FAR *background_page1)
{
    memset(s, 0, sizeof(*s));
    s->background_ram[0] = background_page0;
    s->background_ram[1] = background_page1;
    s->background_vram[0] = 0xFFFFu;
    s->background_vram[1] = 0xFFFFu;
}

void retro_pageflip_sprite_init_vram(retro_pageflip_sprite_t *s,
                                      uint16_t background_page0,
                                      uint16_t background_page1)
{
    memset(s, 0, sizeof(*s));
    s->background_vram[0] = background_page0;
    s->background_vram[1] = background_page1;
}

/*============================================================================
 * BATCH OPERATIONS
 *============================================================================*/

static void add_to_batch(retro_pageflip_sprite_t *s,
                         struct retro_sprite_batch *batch,
                         uint8_t page,
                         uint16_t old_vram,
                         uint16_t new_vram,
                         uint8_t RETRO_FAR *sprite_ram,
                         uint8_t old_x_offset,
                         uint8_t x_offset,
                         uint8_t flags,
                         uint8_t clip_top,
                         uint8_t clip_bottom)
{
    if (s->background_ram[page]) {
        if (clip_top > 0 || clip_bottom > 0) {
            retro_sprite_batch_add_ram_clipped_offsets(
                (retro_sprite_batch_t *)batch,
                old_vram, new_vram, s->background_ram[page], sprite_ram,
                old_x_offset, x_offset, flags, clip_top, clip_bottom);
        } else {
            retro_sprite_batch_add_ram_offsets(
                (retro_sprite_batch_t *)batch,
                old_vram, new_vram, s->background_ram[page], sprite_ram,
                old_x_offset, x_offset, flags);
        }
    } else if (clip_top > 0 || clip_bottom > 0) {
        retro_sprite_batch_add_ram_vram_bg_clipped_offsets(
            (retro_sprite_batch_t *)batch,
            old_vram, new_vram, s->background_vram[page], sprite_ram,
            old_x_offset, x_offset, flags, clip_top, clip_bottom);
    } else {
        retro_sprite_batch_add_ram_vram_bg_offsets(
            (retro_sprite_batch_t *)batch,
            old_vram, new_vram, s->background_vram[page], sprite_ram,
            old_x_offset, x_offset, flags);
    }
}

void retro_pageflip_sprite_add(retro_pageflip_sprite_t *s,
                                struct retro_sprite_batch *batch,
                                uint8_t page,
                                uint16_t new_vram,
                                uint8_t RETRO_FAR *sprite_ram,
                                uint8_t x_offset,
                                uint8_t clip_top,
                                uint8_t clip_bottom)
{
    uint8_t flags = BATCH_SAVE | BATCH_DRAW;
    uint8_t old_x_offset = x_offset;

    if (s->was_visible[page]) {
        old_x_offset = s->x_offset[page];
        flags |= BATCH_RESTORE;

        /* If clip state changed, split restore from save/draw.
         * Restore must use OLD clip (to restore exact # of rows saved),
         * while save/draw use NEW clip values. */
        if (s->clip_top[page] != clip_top ||
            s->clip_bottom[page] != clip_bottom) {

            /* Emit restore-only entry with OLD clip values */
            add_to_batch(s, batch, page, s->vram_addr[page], 0,
                         sprite_ram, old_x_offset, 0, BATCH_RESTORE,
                         s->clip_top[page], s->clip_bottom[page]);
            /* Remove restore from main flags since it's handled separately */
            flags &= ~BATCH_RESTORE;
        }
    }

    /* Add save/draw (and restore if clip state unchanged) */
    add_to_batch(s, batch, page, s->vram_addr[page], new_vram,
                 sprite_ram, old_x_offset, x_offset, flags,
                 clip_top, clip_bottom);

    /* Update state for next time we render this page */
    s->vram_addr[page] = new_vram;
    s->was_visible[page] = 1;
    s->clip_top[page] = clip_top;
    s->clip_bottom[page] = clip_bottom;
    s->x_offset[page] = x_offset;
}

void retro_pageflip_sprite_restore(retro_pageflip_sprite_t *s,
                                    struct retro_sprite_batch *batch,
                                    uint8_t page)
{
    if (!s->was_visible[page]) {
        return;
    }

    add_to_batch(s, batch, page, s->vram_addr[page], 0, NULL,
                 s->x_offset[page], 0, BATCH_RESTORE,
                 s->clip_top[page], s->clip_bottom[page]);

    s->was_visible[page] = 0;
    s->clip_top[page] = 0;
    s->clip_bottom[page] = 0;
    s->x_offset[page] = 0;
}

void retro_pageflip_sprite_invalidate(retro_pageflip_sprite_t *s,
                                       uint8_t page)
{
    s->was_visible[page] = 0;
    s->clip_top[page] = 0;
    s->clip_bottom[page] = 0;
    s->x_offset[page] = 0;
}
