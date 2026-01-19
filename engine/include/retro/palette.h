/*============================================================================
 * RETRO GAME ENGINE - Palette Animation System
 * 
 * Provides hardware palette manipulation for VGA Mode X (256 colors).
 * Features:
 *   - Palette cycling with configurable direction and speed
 *   - Multiple independent cycling ranges
 *   - Fade in/out effects
 *   - Flash effects
 * 
 * Usage:
 *   1. Call retro_palette_init() once at startup
 *   2. Set up cycling ranges with retro_palette_cycle_add()
 *   3. Call retro_palette_update() each frame during VBLANK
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

/*============================================================================
 * TYPES
 *============================================================================*/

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

#endif /* RETRO_PALETTE_H */
