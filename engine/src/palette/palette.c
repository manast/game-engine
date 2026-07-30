/*============================================================================
 * RETRO GAME ENGINE - Palette Animation Implementation
 *============================================================================*/

#include "retro/palette.h"
#include <string.h>
#include <stdio.h>

#ifndef HOST_BUILD
#include <conio.h>
#define FMEMCPY _fmemcpy
#else
/* Host build: use standard memcpy */
#define FMEMCPY memcpy
#define outp(port, val) ((void)0)
#define inp(port) (0)
#endif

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
    FMEMCPY(pal->work_palette, base_palette, 768);
    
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
    
    /* Initialize allocator - all colors free */
    pal->allocator.allocated = 0;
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

/*============================================================================
 * PALETTE BANK ALLOCATOR
 *============================================================================*/

/* Helper: get number of 8-color blocks for a bank size */
static uint8_t size_to_blocks(uint8_t size)
{
    return size >> 3;  /* Divide by 8 */
}

/* Helper: get alignment mask for a bank size (in blocks) */
static uint8_t size_to_alignment(uint8_t size)
{
    /* 8->1, 16->2, 32->4, 64->8, 128->16 blocks */
    return size >> 3;
}

/* Helper: check if size is valid (power of 2, 8-128) */
static uint8_t is_valid_size(uint8_t size)
{
    return (size == 8 || size == 16 || size == 32 || 
            size == 64 || size == 128);
}

/* Helper: create bitmask for N consecutive blocks starting at block 0 */
static uint32_t make_block_mask(uint8_t num_blocks)
{
    if (num_blocks >= 32) return 0xFFFFFFFFUL;
    return (1UL << num_blocks) - 1;
}

int8_t retro_palette_bank_alloc(retro_palette_t *pal, uint8_t size,
                                 retro_palette_bank_t *bank)
{
    uint8_t num_blocks;
    uint8_t alignment;
    uint8_t block;
    uint32_t mask;
    
    if (!is_valid_size(size)) {
        return RETRO_PALETTE_ERR_INVALID;
    }
    
    num_blocks = size_to_blocks(size);
    alignment = size_to_alignment(size);
    mask = make_block_mask(num_blocks);
    
    /* Search for aligned free space */
    for (block = 0; block <= 32 - num_blocks; block += alignment) {
        uint32_t shifted_mask = mask << block;
        
        /* Check if all required blocks are free */
        if ((pal->allocator.allocated & shifted_mask) == 0) {
            /* Found space - mark as allocated */
            pal->allocator.allocated |= shifted_mask;
            
            bank->start_index = block * 8;
            bank->size = size;
            return RETRO_PALETTE_OK;
        }
    }
    
    return RETRO_PALETTE_ERR_NO_SPACE;
}

int8_t retro_palette_bank_alloc_at(retro_palette_t *pal, uint8_t start_index,
                                    uint8_t size, retro_palette_bank_t *bank)
{
    uint8_t num_blocks;
    uint8_t alignment;
    uint8_t block;
    uint32_t mask;
    uint32_t shifted_mask;
    
    if (!is_valid_size(size)) {
        return RETRO_PALETTE_ERR_INVALID;
    }
    
    /* Check alignment */
    if ((start_index % size) != 0) {
        return RETRO_PALETTE_ERR_INVALID;
    }
    
    /* Check bounds */
    if ((uint16_t)start_index + size > 256) {
        return RETRO_PALETTE_ERR_INVALID;
    }
    
    num_blocks = size_to_blocks(size);
    block = start_index >> 3;
    mask = make_block_mask(num_blocks);
    shifted_mask = mask << block;
    
    /* Check if all required blocks are free */
    if ((pal->allocator.allocated & shifted_mask) != 0) {
        return RETRO_PALETTE_ERR_NO_SPACE;
    }
    
    /* Mark as allocated */
    pal->allocator.allocated |= shifted_mask;
    
    bank->start_index = start_index;
    bank->size = size;
    return RETRO_PALETTE_OK;
}

void retro_palette_bank_free(retro_palette_t *pal, const retro_palette_bank_t *bank)
{
    uint8_t num_blocks;
    uint8_t block;
    uint32_t mask;
    uint32_t shifted_mask;
    
    if (bank->size == 0) return;
    
    num_blocks = size_to_blocks(bank->size);
    block = bank->start_index >> 3;
    mask = make_block_mask(num_blocks);
    shifted_mask = mask << block;
    
    /* Clear allocation bits */
    pal->allocator.allocated &= ~shifted_mask;
}

uint8_t retro_palette_is_allocated(retro_palette_t *pal, uint8_t index)
{
    uint8_t block = index >> 3;
    return (pal->allocator.allocated & (1UL << block)) ? 1 : 0;
}

uint16_t retro_palette_get_free_count(retro_palette_t *pal)
{
    uint16_t count = 0;
    uint8_t block;
    
    for (block = 0; block < 32; block++) {
        if ((pal->allocator.allocated & (1UL << block)) == 0) {
            count += 8;  /* 8 colors per block */
        }
    }
    return count;
}

void retro_palette_bank_reset(retro_palette_t *pal)
{
    pal->allocator.allocated = 0;
}

/*============================================================================
 * FILE-BASED PALETTE LOADING
 *============================================================================*/

int8_t retro_palette_load(const char *filename, uint8_t first_color,
                           uint16_t num_colors)
{
    FILE *fp;
    uint16_t i;
    uint8_t r, g, b;
    
    fp = fopen(filename, "rb");
    if (!fp) {
        return RETRO_PALETTE_ERR_FILE;
    }
    
    /* Read from start of file, write to DAC starting at first_color */
    outp(VGA_DAC_WRITE_INDEX, first_color);
    
    for (i = 0; i < num_colors; i++) {
        if (fread(&r, 1, 1, fp) != 1) break;
        if (fread(&g, 1, 1, fp) != 1) break;
        if (fread(&b, 1, 1, fp) != 1) break;
        
        outp(VGA_DAC_DATA, r);
        outp(VGA_DAC_DATA, g);
        outp(VGA_DAC_DATA, b);
    }
    
    fclose(fp);
    return RETRO_PALETTE_OK;
}

int8_t retro_palette_load_to_ram(const char *filename, uint8_t *buffer,
                                  uint16_t num_colors)
{
    FILE *fp;
    size_t bytes_to_read;
    size_t bytes_read;
    
    fp = fopen(filename, "rb");
    if (!fp) {
        return RETRO_PALETTE_ERR_FILE;
    }
    
    bytes_to_read = (size_t)num_colors * 3;
    bytes_read = fread(buffer, 1, bytes_to_read, fp);
    fclose(fp);
    
    if (bytes_read != bytes_to_read) {
        return RETRO_PALETTE_ERR_FILE;
    }
    
    return RETRO_PALETTE_OK;
}

void retro_palette_upload_range(const uint8_t *buffer, uint8_t first_color,
                                 uint16_t num_colors)
{
    uint16_t i;
    
    outp(VGA_DAC_WRITE_INDEX, first_color);
    
    for (i = 0; i < num_colors * 3; i++) {
        outp(VGA_DAC_DATA, buffer[i]);
    }
}

int8_t retro_palette_bank_load(retro_palette_t *pal, const char *filename,
                                const retro_palette_bank_t *bank)
{
    FILE *fp;
    uint16_t i;
    uint8_t r, g, b;
    uint16_t offset;
    
    fp = fopen(filename, "rb");
    if (!fp) {
        return RETRO_PALETTE_ERR_FILE;
    }
    
    /* Read palette colors and upload to DAC at bank's location */
    outp(VGA_DAC_WRITE_INDEX, bank->start_index);
    offset = (uint16_t)bank->start_index * 3;
    
    for (i = 0; i < bank->size; i++) {
        if (fread(&r, 1, 1, fp) != 1) break;
        if (fread(&g, 1, 1, fp) != 1) break;
        if (fread(&b, 1, 1, fp) != 1) break;
        
        /* Write to DAC */
        outp(VGA_DAC_DATA, r);
        outp(VGA_DAC_DATA, g);
        outp(VGA_DAC_DATA, b);
        
        /* Also update work palette if pal is provided */
        if (pal) {
            pal->work_palette[offset] = r;
            pal->work_palette[offset + 1] = g;
            pal->work_palette[offset + 2] = b;
            offset += 3;
        }
    }
    
    fclose(fp);
    return RETRO_PALETTE_OK;
}

uint16_t retro_palette_load_file(retro_palette_t *pal, const char *filename,
                                  uint8_t bank_start, retro_palette_bank_t *bank)
{
    static uint8_t temp_palette[768];  /* Max 256 colors × 3 bytes */
    FILE *fp;
    uint32_t file_size;
    uint16_t num_colors;
    size_t bytes_read;
    int8_t err;
    uint16_t i;
    uint16_t offset;
    
    /* Open file and get size */
    fp = fopen(filename, "rb");
    if (!fp) {
        return 0;
    }
    
    fseek(fp, 0, SEEK_END);
    file_size = (uint32_t)ftell(fp);
    fseek(fp, 0, SEEK_SET);
    
    /* Calculate color count (3 bytes per color, max 256) */
    num_colors = (uint16_t)(file_size / 3);
    if (num_colors > 256) {
        num_colors = 256;
    }
    if (num_colors == 0) {
        fclose(fp);
        return 0;
    }
    
    /* Read palette data */
    bytes_read = fread(temp_palette, 1, (size_t)num_colors * 3, fp);
    fclose(fp);
    
    if (bytes_read != (size_t)num_colors * 3) {
        return 0;
    }
    
    /* Allocate bank with actual size */
    err = retro_palette_bank_alloc_at(pal, bank_start, (uint8_t)num_colors, bank);
    if (err != RETRO_PALETTE_OK) {
        return 0;
    }
    
    /* Copy palette data to work palette */
    offset = (uint16_t)bank_start * 3;
    for (i = 0; i < num_colors * 3; i++) {
        pal->work_palette[offset + i] = temp_palette[i];
    }
    
    return num_colors;
}