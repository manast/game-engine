/*
 * Page-Flip Rendering System Implementation
 * 
 * See pageflip.h for API documentation.
 */

#include "retro/pageflip.h"
#include "retro/modex_sprite_blit.h"
#include "retro/vga.h"
#include <conio.h>

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

void retro_pageflip_init(retro_pageflip_t *pf, 
                          uint16_t screen_stride, 
                          uint16_t buffer_rows)
{
    retro_pageflip_init_custom(pf,
                                PAGEFLIP_PAGE_A_COL,
                                PAGEFLIP_PAGE_B_COL,
                                PAGEFLIP_PAGE_WIDTH,
                                screen_stride,
                                buffer_rows);
}

void retro_pageflip_init_custom(retro_pageflip_t *pf,
                                 uint16_t page_a_col,
                                 uint16_t page_b_col,
                                 uint16_t page_width,
                                 uint16_t screen_stride,
                                 uint16_t buffer_rows)
{
    pf->page_col[0] = page_a_col;
    pf->page_col[1] = page_b_col;
    pf->page_width = page_width;
    pf->screen_stride = screen_stride;
    pf->buffer_rows = buffer_rows;
    pf->vram_row_offset = 0;  /* No HUD by default (backward compatible) */
    
    /* Start with page 0 displayed, rendering to page 1 */
    pf->draw_page = 1;
    pf->show_page = 0;
    
    /* Initialize scroll tracking */
    pf->last_scroll_x[0] = 0;
    pf->last_scroll_x[1] = 0;
    pf->last_scroll_y[0] = 0;
    pf->last_scroll_y[1] = 0;
}

/*============================================================================
 * VRAM ADDRESS CALCULATION
 *============================================================================*/

uint16_t retro_pageflip_calc_start_addr(const retro_pageflip_t *pf,
                                         int page,
                                         int16_t scroll_x,
                                         int16_t scroll_y)
{
    uint16_t page_col = pf->page_col[page & 1];
    uint16_t buffer_row = (uint16_t)(scroll_y % pf->buffer_rows);
    uint16_t row_offset = (buffer_row + pf->vram_row_offset) * pf->screen_stride;
    uint16_t byte_x = (uint16_t)(scroll_x >> 2);
    return page_col + row_offset + byte_x;
}

uint16_t retro_pageflip_calc_sprite_vram(const retro_pageflip_t *pf,
                                          int page,
                                          int16_t screen_x,
                                          int16_t screen_y,
                                          int16_t scroll_x,
                                          int16_t scroll_y)
{
    uint16_t page_col = pf->page_col[page & 1];
    int16_t row_sum = scroll_y + screen_y;
    uint16_t buffer_row;
    int16_t col_sum = scroll_x + screen_x;
    uint16_t byte_x;
    
    /* Handle negative row values correctly - C modulo of negative is negative!
     * We need to wrap to positive buffer row for proper VRAM calculation. */
    if (row_sum < 0) {
        row_sum = row_sum % (int16_t)pf->buffer_rows;
        if (row_sum < 0) {
            row_sum += pf->buffer_rows;
        }
    }
    buffer_row = (uint16_t)(row_sum % pf->buffer_rows);
    
    /* Handle negative column values - clamp to 0 (sprite off-screen left) */
    if (col_sum < 0) {
        byte_x = 0;
    } else {
        /* FIXED: byte_x must be calculated from the SUM, not sum of divisions */
        byte_x = (uint16_t)(col_sum >> 2);
    }
    
    return page_col + (pf->vram_row_offset + buffer_row) * pf->screen_stride + byte_x;
}

uint16_t retro_pageflip_calc_sprite_vram_ex(const retro_pageflip_t *pf,
                                             int page,
                                             int16_t screen_x,
                                             int16_t screen_y,
                                             int16_t scroll_x,
                                             int16_t scroll_y,
                                             uint8_t *x_offset)
{
    uint16_t page_col = pf->page_col[page & 1];
    int16_t row_sum = scroll_y + screen_y;
    uint16_t buffer_row;
    int16_t col_sum = scroll_x + screen_x;
    uint16_t byte_x;
    
    /* Handle negative row values correctly - C modulo of negative is negative!
     * We need to wrap to positive buffer row for proper VRAM calculation. */
    if (row_sum < 0) {
        row_sum = row_sum % (int16_t)pf->buffer_rows;
        if (row_sum < 0) {
            row_sum += pf->buffer_rows;
        }
    }
    buffer_row = (uint16_t)(row_sum % pf->buffer_rows);
    
    /* Handle negative column values similarly */
    if (col_sum < 0) {
        /* For byte_x, just use 0 - sprite is off-screen left anyway */
        byte_x = 0;
        *x_offset = 0;
    } else {
        /* FIXED: byte_x must be calculated from the SUM, not sum of divisions */
        byte_x = (uint16_t)(col_sum >> 2);
        /* Calculate sub-pixel offset (0-3) for auto-dispatch */
        *x_offset = (uint8_t)(col_sum & 3);
    }
    
    return page_col + (pf->vram_row_offset + buffer_row) * pf->screen_stride + byte_x;
}

/*============================================================================
 * PAGE FLIPPING
 *============================================================================*/

void retro_pageflip_flip(retro_pageflip_t *pf,
                          int16_t scroll_x,
                          int16_t scroll_y)
{
    uint16_t start_addr = retro_pageflip_calc_start_addr(pf, pf->draw_page, 
                                                          scroll_x, scroll_y);
    uint8_t pel_pan = (uint8_t)(scroll_x & 3);
    
    /* Use engine's page flip with correct CRTC latching timing */
    retro_vga_flip_to_page(start_addr);
    
    /* Set Horizontal Pel Pan for smooth sub-byte scrolling */
    retro_vga_set_pel_pan_modex(pel_pan);
    
    /* Swap pages */
    pf->show_page = pf->draw_page;
    pf->draw_page = pf->show_page ^ 1;
}

void retro_pageflip_set_page_scroll(retro_pageflip_t *pf,
                                     int page,
                                     int16_t scroll_x,
                                     int16_t scroll_y)
{
    pf->last_scroll_x[page & 1] = scroll_x;
    pf->last_scroll_y[page & 1] = scroll_y;
}

void retro_pageflip_get_page_scroll(const retro_pageflip_t *pf,
                                     int page,
                                     int16_t *scroll_x,
                                     int16_t *scroll_y)
{
    *scroll_x = pf->last_scroll_x[page & 1];
    *scroll_y = pf->last_scroll_y[page & 1];
}

/*============================================================================
 * SPRITE STATE HELPERS
 *============================================================================*/

void retro_sprite_page_state_init(retro_sprite_page_state_t state[2],
                                   uint16_t scratch_page0,
                                   uint16_t scratch_page1)
{
    state[0].vram_addr = 0;
    state[0].scratch_addr = scratch_page0;
    state[0].bg_saved = 0;
    state[0].x_offset = 0;
    
    state[1].vram_addr = 0;
    state[1].scratch_addr = scratch_page1;
    state[1].bg_saved = 0;
    state[1].x_offset = 0;
}

void retro_sprite_save_bg(retro_sprite_page_state_t *state,
                           uint16_t vram_addr,
                           uint16_t stride)
{
    /* Use Write Mode 1 strided save - both screen and scratch at stride intervals */
    modex_save_bg_aligned_strided(vram_addr, state->scratch_addr, stride, stride);
    
    state->vram_addr = vram_addr;
    state->bg_saved = 1;
}

void retro_sprite_restore_bg(retro_sprite_page_state_t *state,
                              uint16_t stride)
{
    if (!state->bg_saved) return;
    
    /* Use Write Mode 1 strided restore - both screen and scratch at stride intervals */
    modex_restore_bg_aligned_strided(state->vram_addr, state->scratch_addr, stride, stride);
    
    state->bg_saved = 0;
}
