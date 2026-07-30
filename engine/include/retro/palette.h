/*============================================================================
 * RETRO GAME ENGINE - Palette Animation System
 * 
 * Provides hardware palette manipulation for VGA Mode X (256 colors).
 * Features:
 *   - Palette cycling with configurable direction and speed
 *   - Multiple independent cycling ranges
 *   - Fade in/out effects
 *   - Flash effects
 *   - Palette bank allocator for managing color slots
 *   - File-based palette loading
 * 
 * Usage:
 *   1. Call retro_palette_init() once at startup
 *   2. Optionally use retro_palette_bank_alloc() to reserve color ranges
 *   3. Set up cycling ranges with retro_palette_cycle_add()
 *   4. Call retro_palette_update() each frame during VBLANK
 *============================================================================*/
#ifndef RETRO_PALETTE_H
#define RETRO_PALETTE_H

#include <stdint.h>

/*============================================================================
 * CONSTANTS
 *============================================================================*/

/* Maximum number of concurrent palette cycling ranges */
#define RETRO_PALETTE_MAX_CYCLES    8

/* Cycling direction */
#define RETRO_PALETTE_CYCLE_FORWARD   1   /* Colors shift toward higher indices */
#define RETRO_PALETTE_CYCLE_BACKWARD -1   /* Colors shift toward lower indices */

/* Bank sizes for allocator (must be powers of 2) */
#define RETRO_PALETTE_BANK_8     8
#define RETRO_PALETTE_BANK_16   16
#define RETRO_PALETTE_BANK_32   32
#define RETRO_PALETTE_BANK_64   64
#define RETRO_PALETTE_BANK_128 128

/* Error codes for palette operations */
#define RETRO_PALETTE_OK             0
#define RETRO_PALETTE_ERR_NO_SPACE  -1
#define RETRO_PALETTE_ERR_INVALID   -2
#define RETRO_PALETTE_ERR_FILE      -3

/*============================================================================
 * TYPES
 *============================================================================*/

/* Palette bank allocation info */
typedef struct {
    uint8_t  start_index;    /* Starting palette index */
    uint8_t  size;           /* Number of colors (8, 16, 32, 64, or 128) */
} retro_palette_bank_t;

/* Palette bank allocator state 
 * Uses a bitmap where each bit represents an 8-color block.
 * 256 colors / 8 = 32 blocks tracked by a 32-bit bitmap.
 */
typedef struct {
    uint32_t allocated;      /* Bitmap: bit N = colors [N*8 .. N*8+7] */
} retro_palette_allocator_t;

/* Single palette cycling range */
typedef struct {
    uint8_t  start_index;    /* First palette index in cycle range */
    uint8_t  count;          /* Number of colors in cycle (0 = disabled) */
    int8_t   direction;      /* FORWARD (+1) or BACKWARD (-1) */
    uint8_t  speed;          /* Frames between cycle steps (1 = every frame) */
    uint8_t  tick;           /* Internal counter */
    uint8_t  offset;         /* Current rotation offset */
} retro_palette_cycle_t;

/* Fade effect state */
typedef struct {
    uint8_t  active;         /* 1 if fade in progress */
    uint8_t  target;         /* Target brightness (0=black, 63=full) */
    uint8_t  current;        /* Current brightness level */
    uint8_t  speed;          /* Steps per frame */
} retro_palette_fade_t;

/* Flash effect state */
typedef struct {
    uint8_t  active;         /* 1 if flash in progress */
    uint8_t  r, g, b;        /* Flash color */
    uint8_t  intensity;      /* Current intensity (0-63) */
    int8_t   decay;          /* Decay rate per frame */
} retro_palette_flash_t;

/* Main palette system state */
typedef struct {
    const uint8_t *base_palette;     /* Pointer to original 768-byte palette */
    uint8_t        work_palette[768]; /* Working copy for modifications */
    
    retro_palette_cycle_t cycles[RETRO_PALETTE_MAX_CYCLES];
    uint8_t               cycle_count;
    
    retro_palette_fade_t  fade;
    retro_palette_flash_t flash;
    
    retro_palette_allocator_t allocator;  /* Bank allocation tracker */
} retro_palette_t;

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

/**
 * Initialize the palette system.
 * 
 * @param pal           Palette state structure
 * @param base_palette  Pointer to 768-byte RGB palette data (kept as reference)
 */
void retro_palette_init(retro_palette_t *pal, const uint8_t *base_palette);

/**
 * Upload the full palette to VGA DAC.
 * Call once after init, or after major palette changes.
 * Should be called during VBLANK.
 * 
 * @param pal  Palette state
 */
void retro_palette_upload(retro_palette_t *pal);

/*============================================================================
 * PALETTE CYCLING
 *============================================================================*/

/**
 * Add a palette cycling range.
 * 
 * @param pal         Palette state
 * @param start       First palette index to cycle
 * @param count       Number of colors in range (e.g., 16)
 * @param direction   RETRO_PALETTE_CYCLE_FORWARD or BACKWARD
 * @param speed       Frames between steps (1 = fastest, 255 = slowest)
 * @return            Cycle slot index (0-7), or -1 if no slots available
 */
int8_t retro_palette_cycle_add(retro_palette_t *pal, 
                                uint8_t start, uint8_t count,
                                int8_t direction, uint8_t speed);

/**
 * Remove a palette cycling range.
 * 
 * @param pal   Palette state
 * @param slot  Cycle slot index returned by cycle_add()
 */
void retro_palette_cycle_remove(retro_palette_t *pal, uint8_t slot);

/**
 * Remove all palette cycling ranges.
 * 
 * @param pal  Palette state
 */
void retro_palette_cycle_clear(retro_palette_t *pal);

/**
 * Modify cycling parameters for an existing range.
 * 
 * @param pal        Palette state
 * @param slot       Cycle slot index
 * @param direction  New direction (or 0 to keep current)
 * @param speed      New speed (or 0 to keep current)
 */
void retro_palette_cycle_modify(retro_palette_t *pal, uint8_t slot,
                                 int8_t direction, uint8_t speed);

/*============================================================================
 * FADE EFFECTS
 *============================================================================*/

/**
 * Start a fade to black effect.
 * 
 * @param pal    Palette state
 * @param speed  Fade speed (1 = slow, 8 = fast)
 */
void retro_palette_fade_out(retro_palette_t *pal, uint8_t speed);

/**
 * Start a fade from black to full brightness.
 * 
 * @param pal    Palette state
 * @param speed  Fade speed (1 = slow, 8 = fast)
 */
void retro_palette_fade_in(retro_palette_t *pal, uint8_t speed);

/**
 * Check if a fade is currently in progress.
 * 
 * @param pal  Palette state
 * @return     1 if fading, 0 if complete
 */
uint8_t retro_palette_is_fading(retro_palette_t *pal);

/*============================================================================
 * FLASH EFFECTS
 *============================================================================*/

/**
 * Trigger a screen flash effect (e.g., for damage or explosions).
 * 
 * @param pal        Palette state
 * @param r, g, b    Flash color (0-63 each)
 * @param intensity  Initial intensity (0-63)
 * @param decay      Decay rate per frame (higher = faster fade)
 */
void retro_palette_flash(retro_palette_t *pal, 
                          uint8_t r, uint8_t g, uint8_t b,
                          uint8_t intensity, uint8_t decay);

/*============================================================================
 * UPDATE (call every frame during VBLANK)
 *============================================================================*/

/**
 * Update all palette effects and write changes to VGA DAC.
 * MUST be called during VBLANK for glitch-free updates.
 * 
 * @param pal  Palette state
 */
void retro_palette_update(retro_palette_t *pal);

/*============================================================================
 * DIRECT PALETTE ACCESS
 *============================================================================*/

/**
 * Set a single palette entry.
 * Changes are applied on next retro_palette_update().
 * 
 * @param pal    Palette state
 * @param index  Palette index (0-255)
 * @param r,g,b  Color values (0-63 each)
 */
void retro_palette_set_color(retro_palette_t *pal, uint8_t index,
                              uint8_t r, uint8_t g, uint8_t b);

/**
 * Get a palette entry from the base palette.
 * 
 * @param pal    Palette state
 * @param index  Palette index (0-255)
 * @param r,g,b  Output color values
 */
void retro_palette_get_color(retro_palette_t *pal, uint8_t index,
                              uint8_t *r, uint8_t *g, uint8_t *b);

/*============================================================================
 * PALETTE BANK ALLOCATOR
 * 
 * Manages allocation of color ranges within the 256-color palette.
 * Banks are aligned to their size (e.g., 16-color bank starts at 0, 16, 32...).
 * This allows multiple sprite sheets/tilesets to share the palette efficiently.
 *============================================================================*/

/**
 * Allocate a bank of palette colors.
 * 
 * Banks are aligned to their size for efficient allocation:
 *   - 8-color banks start at indices: 0, 8, 16, 24, ...
 *   - 16-color banks start at: 0, 16, 32, 48, ...
 *   - 32-color banks start at: 0, 32, 64, 96, ...
 *   - 64-color banks start at: 0, 64, 128, 192
 *   - 128-color banks start at: 0, 128
 * 
 * @param pal   Palette state
 * @param size  Bank size (8, 16, 32, 64, or 128)
 * @param bank  Output: allocated bank info (start_index and size)
 * @return      RETRO_PALETTE_OK on success, RETRO_PALETTE_ERR_* on failure
 */
int8_t retro_palette_bank_alloc(retro_palette_t *pal, uint8_t size,
                                 retro_palette_bank_t *bank);

/**
 * Allocate a specific bank of palette colors.
 * 
 * Use this when you need colors at a specific index (e.g., for compatibility
 * with existing assets or to reserve index 0 for transparency).
 * 
 * @param pal          Palette state
 * @param start_index  Requested starting index (must be aligned to size)
 * @param size         Bank size (8, 16, 32, 64, or 128)
 * @param bank         Output: allocated bank info
 * @return             RETRO_PALETTE_OK on success, RETRO_PALETTE_ERR_* on failure
 */
int8_t retro_palette_bank_alloc_at(retro_palette_t *pal, uint8_t start_index,
                                    uint8_t size, retro_palette_bank_t *bank);

/**
 * Free a previously allocated palette bank.
 * 
 * @param pal   Palette state
 * @param bank  Bank to free (as returned by bank_alloc)
 */
void retro_palette_bank_free(retro_palette_t *pal, const retro_palette_bank_t *bank);

/**
 * Check if a palette index is within an allocated bank.
 * 
 * @param pal    Palette state
 * @param index  Palette index to check
 * @return       1 if allocated, 0 if free
 */
uint8_t retro_palette_is_allocated(retro_palette_t *pal, uint8_t index);

/**
 * Get the number of free colors available.
 * 
 * @param pal  Palette state
 * @return     Number of unallocated color slots (0-256)
 */
uint16_t retro_palette_get_free_count(retro_palette_t *pal);

/**
 * Reset the allocator, marking all colors as free.
 * Does NOT modify the actual palette colors.
 * 
 * @param pal  Palette state
 */
void retro_palette_bank_reset(retro_palette_t *pal);

/*============================================================================
 * FILE-BASED PALETTE LOADING
 * 
 * Load palette data from .pal files (768-byte raw format with 6-bit VGA values).
 *============================================================================*/

/**
 * Load a palette from file and upload to VGA DAC.
 * 
 * @param filename     Path to .pal file (768 bytes, 6-bit RGB values)
 * @param first_color  Starting DAC index to write to
 * @param num_colors   Number of colors to load (reads from start of file)
 * @return             RETRO_PALETTE_OK on success, RETRO_PALETTE_ERR_FILE on error
 */
int8_t retro_palette_load(const char *filename, uint8_t first_color,
                           uint16_t num_colors);

/**
 * Load a palette from file into a RAM buffer.
 * Does NOT upload to VGA DAC.
 * 
 * @param filename     Path to .pal file
 * @param buffer       Output buffer (3 bytes per color, 6-bit values)
 * @param num_colors   Number of colors to load
 * @return             RETRO_PALETTE_OK on success, RETRO_PALETTE_ERR_FILE on error
 */
int8_t retro_palette_load_to_ram(const char *filename, uint8_t *buffer,
                                  uint16_t num_colors);

/**
 * Upload palette data from RAM to VGA DAC.
 * 
 * @param buffer       Palette data (3 bytes per color, 6-bit values)
 * @param first_color  Starting DAC index
 * @param num_colors   Number of colors to upload
 */
void retro_palette_upload_range(const uint8_t *buffer, uint8_t first_color,
                                 uint16_t num_colors);

/**
 * Load a palette into an allocated bank.
 * 
 * Convenience function that loads a .pal file directly into a bank's
 * color range. The file should contain at least bank->size colors.
 * 
 * @param pal       Palette state
 * @param filename  Path to .pal file
 * @param bank      Previously allocated bank
 * @return          RETRO_PALETTE_OK on success, RETRO_PALETTE_ERR_FILE on error
 */
int8_t retro_palette_bank_load(retro_palette_t *pal, const char *filename,
                                const retro_palette_bank_t *bank);

/**
 * Load a palette file and automatically allocate a bank for it.
 * 
 * Determines the number of colors from the file size, allocates a bank
 * at the specified starting index, and loads the palette data.
 * 
 * This is the recommended function for loading asset palettes - it handles
 * file reading, size detection, bank allocation, and palette buffer setup
 * in a single call.
 * 
 * @param pal         Palette state (must be initialized)
 * @param filename    Path to .pal file
 * @param bank_start  Starting color index for this bank (0-255)
 * @param bank        Output: allocated bank info
 * @return            Number of colors loaded, or 0 on error
 */
uint16_t retro_palette_load_file(retro_palette_t *pal, const char *filename,
                                  uint8_t bank_start, retro_palette_bank_t *bank);

#endif /* RETRO_PALETTE_H */
