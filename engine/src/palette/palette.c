/*============================================================================
 * RETRO GAME ENGINE - Palette Animation Implementation
 *============================================================================*/

#include "retro/palette.h"
#include <conio.h>
#include <string.h>

/* VGA DAC ports */
#define VGA_DAC_WRITE_INDEX  0x3C8
#define VGA_DAC_DATA         0x3C9

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

void retro_palette_init(retro_palette_t *pal, const uint8_t *base_palette)
{
    uint8_t i;
    
    pal->base_palette = base_palette;
    
    /* Copy base palette to work palette */
    _fmemcpy(pal->work_palette, base_palette, 768);
    
    /* Clear all cycles */
    for (i = 0; i < RETRO_PALETTE_MAX_CYCLES; i++) {
        pal->cycles[i].count = 0;  /* Disabled */
    }
    pal->cycle_count = 0;
    
    /* Clear fade state */
    pal->fade.active = 0;
    pal->fade.current = 63;  /* Full brightness */
    
    /* Clear flash state */
    pal->flash.active = 0;
    pal->flash.intensity = 0;
}

void retro_palette_upload(retro_palette_t *pal)
{
    uint16_t i;
    
    /* Set starting index to 0 */
    outp(VGA_DAC_WRITE_INDEX, 0);
    
    /* Write all 256 colors */
    for (i = 0; i < 768; i++) {
        outp(VGA_DAC_DATA, pal->work_palette[i]);
    }
}

/*============================================================================
 * PALETTE CYCLING
 *============================================================================*/

int8_t retro_palette_cycle_add(retro_palette_t *pal, 
                                uint8_t start, uint8_t count,
                                int8_t direction, uint8_t speed)
{
    uint8_t i;
    
    /* Find empty slot */
    for (i = 0; i < RETRO_PALETTE_MAX_CYCLES; i++) {
        if (pal->cycles[i].count == 0) {
            pal->cycles[i].start_index = start;
            pal->cycles[i].count = count;
            pal->cycles[i].direction = direction;
            pal->cycles[i].speed = speed;
            pal->cycles[i].tick = 0;
            pal->cycles[i].offset = 0;
            pal->cycle_count++;
            return (int8_t)i;
        }
    }
    
    return -1;  /* No slots available */
}

void retro_palette_cycle_remove(retro_palette_t *pal, uint8_t slot)
{
    if (slot < RETRO_PALETTE_MAX_CYCLES && pal->cycles[slot].count > 0) {
        pal->cycles[slot].count = 0;
        pal->cycle_count--;
        
        /* Restore original colors for this range */
        /* (will be updated on next retro_palette_update) */
    }
}

void retro_palette_cycle_clear(retro_palette_t *pal)
{
    uint8_t i;
    
    for (i = 0; i < RETRO_PALETTE_MAX_CYCLES; i++) {
        pal->cycles[i].count = 0;
    }
    pal->cycle_count = 0;
}

void retro_palette_cycle_modify(retro_palette_t *pal, uint8_t slot,
                                 int8_t direction, uint8_t speed)
{
    if (slot < RETRO_PALETTE_MAX_CYCLES && pal->cycles[slot].count > 0) {
        if (direction != 0) {
            pal->cycles[slot].direction = direction;
        }
        if (speed > 0) {
            pal->cycles[slot].speed = speed;
        }
    }
}

/*============================================================================
 * FADE EFFECTS
 *============================================================================*/

void retro_palette_fade_out(retro_palette_t *pal, uint8_t speed)
{
    pal->fade.active = 1;
    pal->fade.target = 0;
    pal->fade.speed = speed;
}

void retro_palette_fade_in(retro_palette_t *pal, uint8_t speed)
{
    pal->fade.active = 1;
    pal->fade.target = 63;
    pal->fade.speed = speed;
}

uint8_t retro_palette_is_fading(retro_palette_t *pal)
{
    return pal->fade.active;
}

/*============================================================================
 * FLASH EFFECTS
 *============================================================================*/

void retro_palette_flash(retro_palette_t *pal, 
                          uint8_t r, uint8_t g, uint8_t b,
                          uint8_t intensity, uint8_t decay)
{
    pal->flash.active = 1;
    pal->flash.r = r;
    pal->flash.g = g;
    pal->flash.b = b;
    pal->flash.intensity = intensity;
    pal->flash.decay = decay;
}

/*============================================================================
 * UPDATE
 *============================================================================*/

/* Internal: process a single cycle range */
static void process_cycle(retro_palette_t *pal, retro_palette_cycle_t *cycle)
{
    uint8_t i;
    uint16_t base_offset;
    
    if (cycle->count == 0) return;
    
    /* Advance tick counter */
    cycle->tick++;
    if (cycle->tick >= cycle->speed) {
        cycle->tick = 0;
        
        /* Advance rotation offset */
        if (cycle->direction > 0) {
            cycle->offset = (cycle->offset + 1) % cycle->count;
        } else {
            cycle->offset = (cycle->offset + cycle->count - 1) % cycle->count;
        }
    }
    
    /* Write cycled colors to DAC */
    base_offset = (uint16_t)cycle->start_index * 3;
    
    outp(VGA_DAC_WRITE_INDEX, cycle->start_index);
    
    for (i = 0; i < cycle->count; i++) {
        uint8_t src_idx = (i + cycle->offset) % cycle->count;
        uint16_t src_offset = base_offset + (uint16_t)src_idx * 3;
        
        outp(VGA_DAC_DATA, pal->base_palette[src_offset]);
        outp(VGA_DAC_DATA, pal->base_palette[src_offset + 1]);
        outp(VGA_DAC_DATA, pal->base_palette[src_offset + 2]);
    }
}

/* Internal: apply fade brightness to a color component */
static uint8_t apply_fade(uint8_t color, uint8_t brightness)
{
    return (uint8_t)(((uint16_t)color * brightness) / 63);
}

/* Internal: blend flash color with base color */
static uint8_t apply_flash(uint8_t base, uint8_t flash_color, uint8_t intensity)
{
    uint16_t blended = ((uint16_t)base * (63 - intensity) + 
                        (uint16_t)flash_color * intensity) / 63;
    return (uint8_t)(blended > 63 ? 63 : blended);
}

void retro_palette_update(retro_palette_t *pal)
{
    uint8_t i;
    
    /* Process fade effect */
    if (pal->fade.active) {
        if (pal->fade.current < pal->fade.target) {
            pal->fade.current += pal->fade.speed;
            if (pal->fade.current >= pal->fade.target) {
                pal->fade.current = pal->fade.target;
                pal->fade.active = 0;
            }
        } else if (pal->fade.current > pal->fade.target) {
            if (pal->fade.current >= pal->fade.speed) {
                pal->fade.current -= pal->fade.speed;
            } else {
                pal->fade.current = 0;
            }
            if (pal->fade.current <= pal->fade.target) {
                pal->fade.current = pal->fade.target;
                pal->fade.active = 0;
            }
        }
    }
    
    /* Process flash effect */
    if (pal->flash.active) {
        if (pal->flash.intensity > pal->flash.decay) {
            pal->flash.intensity -= pal->flash.decay;
        } else {
            pal->flash.intensity = 0;
            pal->flash.active = 0;
        }
    }
    
    /* Process palette cycles (write directly to DAC) */
    for (i = 0; i < RETRO_PALETTE_MAX_CYCLES; i++) {
        process_cycle(pal, &pal->cycles[i]);
    }
    
    /* If fade or flash active, need to update full palette */
    if (pal->fade.current < 63 || pal->flash.intensity > 0) {
        uint16_t j;
        
        outp(VGA_DAC_WRITE_INDEX, 0);
        
        for (j = 0; j < 256; j++) {
            uint16_t offset = j * 3;
            uint8_t r = pal->base_palette[offset];
            uint8_t g = pal->base_palette[offset + 1];
            uint8_t b = pal->base_palette[offset + 2];
            
            /* Apply fade */
            if (pal->fade.current < 63) {
                r = apply_fade(r, pal->fade.current);
                g = apply_fade(g, pal->fade.current);
                b = apply_fade(b, pal->fade.current);
            }
            
            /* Apply flash */
            if (pal->flash.intensity > 0) {
                r = apply_flash(r, pal->flash.r, pal->flash.intensity);
                g = apply_flash(g, pal->flash.g, pal->flash.intensity);
                b = apply_flash(b, pal->flash.b, pal->flash.intensity);
            }
            
            outp(VGA_DAC_DATA, r);
            outp(VGA_DAC_DATA, g);
            outp(VGA_DAC_DATA, b);
        }
    }
}

/*============================================================================
 * DIRECT PALETTE ACCESS
 *============================================================================*/

void retro_palette_set_color(retro_palette_t *pal, uint8_t index,
                              uint8_t r, uint8_t g, uint8_t b)
{
    uint16_t offset = (uint16_t)index * 3;
    pal->work_palette[offset] = r;
    pal->work_palette[offset + 1] = g;
    pal->work_palette[offset + 2] = b;
}

void retro_palette_get_color(retro_palette_t *pal, uint8_t index,
                              uint8_t *r, uint8_t *g, uint8_t *b)
{
    uint16_t offset = (uint16_t)index * 3;
    *r = pal->base_palette[offset];
    *g = pal->base_palette[offset + 1];
    *b = pal->base_palette[offset + 2];
}
