/*============================================================================
 * RETRO GAME ENGINE - VRAM Asset Manager
 * 
 * A VRAM allocation system for tiles, sprites, and scratch buffers.
 * 
 * Key Features:
 *   - Multiple asset sizes: 4×4, 8×8, 16×16 pixels
 *   - Tile-sheets and sprite-sheets for batch operations
 *   - Named asset groups for level-based loading
 *   - Automatic spacing for horizontal/vertical scroll modes
 *   - Reference tracking for shared assets
 *   - Capacity validation before assets are uploaded
 * 
 * Architecture:
 *   The VRAM cache region (cols 96-255 in vertical mode) is managed as a
 *   linear allocator with regions for different asset types. Each region
 *   is allocated linearly. Unload/evict updates sheet state but does not
 *   reclaim region space; call retro_vram_assets_reset() to rewind regions.
 * 
 * Usage Flow:
 *   1. retro_vram_assets_init() - Initialize with VRAM layout
 *   2. Define tile-sheets and sprite-sheets (static asset definitions)
 *   3. retro_vram_assets_load_sheet() - Load sheets as needed
 *   4. Use allocated VRAM offsets for blitting
 *   5. retro_vram_assets_reset() - Rewind regions during a safe transition
 *============================================================================*/
#ifndef RETRO_VRAM_ASSETS_H
#define RETRO_VRAM_ASSETS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * CONSTANTS
 *============================================================================*/

/* Maximum concurrent sheets in VRAM */
#define VRAM_MAX_SHEETS          16

/* Maximum assets per sheet */
#define VRAM_MAX_ASSETS_PER_SHEET 256

/* Maximum scratch slots */
#define VRAM_MAX_SCRATCH_SLOTS   64

/* Asset type flags */
#define VRAM_ASSET_TILE          0x01   /* Opaque tile (no mask) */
#define VRAM_ASSET_SPRITE        0x02   /* Masked sprite (single direction) */
#define VRAM_ASSET_SPRITE_MIRROR 0x03   /* Masked sprite with pre-mirrored data */
#define VRAM_ASSET_SCRATCH       0x04   /* Background save buffer */

/* Storage mode */
#define VRAM_MODE_PACKED         0      /* Horizontal scroll mode */
#define VRAM_MODE_STRIDED        1      /* Vertical scroll mode */

/* Asset sizes - must match composite_types.h which may define these as macros */
#ifndef VRAM_SIZE_4x4
typedef enum {
    VRAM_SIZE_4x4   = 0,    /* 4×4 pixels (tiny particles) */
    VRAM_SIZE_8x8   = 1,    /* 8×8 pixels (small tiles/bullets) */
    VRAM_SIZE_16x16 = 2,    /* 16×16 pixels (standard) */
    VRAM_SIZE_COUNT = 3
} vram_asset_size_t;
#else
/* If macros already defined (via composite_types.h), just declare the typedef */
typedef uint8_t vram_asset_size_t;
#define VRAM_SIZE_COUNT 3
#endif

/* Error codes */
typedef enum {
    VRAM_OK                  =  0,
    VRAM_ERR_NO_SPACE        = -1,  /* Insufficient VRAM */
    VRAM_ERR_SHEET_FULL      = -2,  /* Too many sheets loaded */
    VRAM_ERR_INVALID_PARAM   = -3,  /* Bad parameter */
    VRAM_ERR_NOT_FOUND       = -4,  /* Sheet/asset not found */
    VRAM_ERR_ALREADY_LOADED  = -5,  /* Sheet already in VRAM */
    VRAM_ERR_IN_USE          = -6   /* Cannot evict, still referenced */
} vram_error_t;

/*============================================================================
 * SIZE TABLES (bytes per asset in VRAM)
 * 
 * CORRECT SIZE MODEL:
 * 
 * TILES (opaque, no mask):
 *   256 bytes for 16×16 (one byte per pixel, 256 pixels)
 *   
 * SPRITES (with 1-bit-per-pixel mask):
 *   For nibble-aligned sprites, mask = 1 bit per pixel = pixels/8 bytes
 *   16×16 sprite: 256 pixels + 32 mask bytes = 288 bytes (+12.5% overhead)
 *   
 * MIRRORED SPRITES (pixel data shared, only mask duplicated):
 *   The blitter reverses pixel read order for flipping.
 *   Only the MASK needs duplication (bit reversal is expensive at runtime).
 *   16×16 mirrored: 256 pixels + 32 normal mask + 32 flipped mask = 320 bytes
 *   
 * SCRATCH (background save):
 *   Pixel data only: (pixels / 4 planes) per row
 *============================================================================*/

/*
 * Size breakdown for each asset size:
 * 
 * | Size  | Pixels | Pixel Data | Mask   | Sprite Total | +Mirror Mask | Mirror Total |
 * |-------|--------|------------|--------|--------------|--------------|---------------|
 * | 4×4   | 16     | 16 bytes   | 2 B    | 18 bytes     | +2 B         | 20 bytes      |
 * | 8×8   | 64     | 64 bytes   | 8 B    | 72 bytes     | +8 B         | 80 bytes      |
 * | 16×16 | 256    | 256 bytes  | 32 B   | 288 bytes    | +32 B        | 320 bytes     |
 * 
 * Overhead: Sprites +12.5%, Mirrored +25% (vs tiles)
 * 
 * MIRRORED SPRITES:
 *   Sprites that need horizontal flipping (e.g., character facing left/right)
 *   require pre-mirrored mask data because VGA Bit Mask works at byte level.
 *   The blitter reverses pixel read order - only mask bits need duplication.
 *   Storage: [pixel_data][normal_mask][mirrored_mask]
 */

/*============================================================================
 * ASSET DEFINITION (in ROM/RAM, not yet loaded)
 *============================================================================*/

/**
 * Single asset definition within a sheet.
 * The pixel data pointer can be NULL for placeholder slots.
 */
typedef struct {
    const uint8_t *data;        /* Pointer to pixel data (NULL if empty) */
    uint8_t index;              /* Index within sheet (0-255) */
    uint8_t transparent;        /* Transparent color (sprites only) */
} vram_asset_def_t;

/**
 * Asset sheet definition (tiles or sprites).
 * This is the "manifest" of what can be loaded - it exists in ROM/RAM.
 *
 * For VRAM_ASSET_SPRITE_MIRROR type:
 *   - data contains BOTH normal and mirrored versions interleaved
 *   - Each sprite row: [normal: mask+4pix][mirrored: mask+4pix]
 *   - Total row width is doubled (e.g., 40 bytes for 16×16)
 *   - Use retro_vram_assets_get_mirror_offset() to get flipped version
 */
typedef struct {
    const char *name;           /* Sheet name for debugging/lookup */
    uint8_t type;               /* VRAM_ASSET_TILE, SPRITE, or SPRITE_MIRROR */
    vram_asset_size_t size;     /* Asset size (4×4, 8×8, 16×16) */
    uint16_t count;             /* Number of assets in sheet */
    const uint8_t *data;        /* Contiguous pixel data (count × size_bytes) */
    uint8_t transparent;        /* Transparent color (sprites) */
    
    /* Level binding (0 = always loaded, 0xFF = manual only) */
    uint8_t level_mask;         /* Bitmask of levels that use this sheet */
    
    /* Per-asset data pointer (NULL = use contiguous data) */
    const vram_asset_def_t *assets; /* Optional per-asset definitions */
} vram_sheet_def_t;

/*============================================================================
 * LOADED SHEET STATE (in VRAM)
 *============================================================================*/

/**
 * Tracks a sheet that has been loaded into VRAM.
 */
typedef struct {
    const vram_sheet_def_t *def;  /* Pointer to definition */
    uint16_t vram_base;           /* VRAM offset where sheet starts */
    uint16_t vram_size;           /* Total VRAM bytes used */
    uint8_t ref_count;            /* Reference count (0 = can evict) */
    uint8_t loaded;               /* 1 = in VRAM, 0 = evicted */
    uint32_t last_used;           /* Frame number for LRU */
} vram_sheet_loaded_t;

/*============================================================================
 * SCRATCH ALLOCATION
 *============================================================================*/

/**
 * Scratch region for background saves.
 * Separate from tile/sprite cache to allow different lifetime management.
 */
typedef struct {
    uint16_t base;               /* VRAM base address */
    uint16_t next_offset;        /* Next free offset */
    vram_asset_size_t size;      /* Size of scratch slots */
    uint8_t mode;                /* PACKED or STRIDED */
    uint16_t stride;             /* Screen stride (strided mode) */
    uint8_t count;               /* Allocated slot count */
    uint8_t max_slots;           /* Maximum slots available */
} vram_scratch_region_t;

/*============================================================================
 * VRAM ASSET MANAGER STATE
 *============================================================================*/

typedef struct {
    /* Cache region bounds (columns in strided mode, bytes in packed) */
    uint16_t cache_start;        /* First usable VRAM address */
    uint16_t cache_end;          /* Last usable VRAM address + 1 */
    
    /* Storage mode */
    uint8_t mode;                /* PACKED or STRIDED */
    uint16_t stride;             /* Screen stride (strided mode only) */
    
    /* Tile region (opaque tiles, no mask) */
    uint16_t tile_base;          /* VRAM base for tiles */
    uint16_t tile_next;          /* Next free tile offset */
    uint16_t tile_end;           /* End of tile region */
    
    /* Sprite region (masked sprites) */
    uint16_t sprite_base;        /* VRAM base for sprites */
    uint16_t sprite_next;        /* Next free sprite offset */
    uint16_t sprite_end;         /* End of sprite region */
    
    /* Scratch region (background saves) */
    vram_scratch_region_t scratch;
    
    /* Loaded sheets tracking */
    vram_sheet_loaded_t sheets[VRAM_MAX_SHEETS];
    uint8_t sheet_count;
    
    /* Frame counter for LRU */
    uint32_t frame_counter;
    
    /* Current level (for auto-loading) */
    uint8_t current_level;
} vram_assets_t;

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

/**
 * Initialize the VRAM asset manager.
 * 
 * @param assets       Asset manager state
 * @param mode         VRAM_MODE_PACKED or VRAM_MODE_STRIDED
 * @param stride       Screen stride (required for strided mode)
 * @param cache_start  First usable VRAM column (e.g., 96 for vertical mode)
 * @param cache_end    Last usable VRAM column + 1 (e.g., 256)
 */
void retro_vram_assets_init(vram_assets_t *assets,
                            uint8_t mode,
                            uint16_t stride,
                            uint16_t cache_start_col,
                            uint16_t cache_end_col);

/**
 * Configure region split between tiles and sprites.
 * By default, tiles and sprites share the same pool (50/50 split).
 * 
 * @param assets           Asset manager state
 * @param tile_cols        Number of columns for tiles
 * @param sprite_cols      Number of columns for sprites
 * @param scratch_cols     Number of columns for scratch
 */
void retro_vram_assets_configure_regions(vram_assets_t *assets,
                                          uint8_t tile_cols,
                                          uint8_t sprite_cols,
                                          uint8_t scratch_cols);

/**
 * Reset all allocations (level transition).
 * Invalidates all tracked sheets, offsets, and reference counts, then rewinds
 * the tile, sprite, and scratch regions. Call only after renderers have stopped
 * using every offset returned by this manager.
 * 
 * @param assets  Asset manager state
 */
void retro_vram_assets_reset(vram_assets_t *assets);

/*============================================================================
 * SHEET LOADING / UNLOADING
 *============================================================================*/

/**
 * Load a tile or sprite sheet into VRAM.
 * Allocates VRAM space and uploads all assets.
 * 
 * @param assets  Asset manager state
 * @param sheet   Sheet definition to load
 * @return        VRAM base offset, or error code (< 0)
 */
int16_t retro_vram_assets_load_sheet(vram_assets_t *assets,
                                      const vram_sheet_def_t *sheet);

/**
 * Release one reference to a sheet.
 * This does not mark the sheet unloaded or reclaim its allocation.
 * 
 * @param assets  Asset manager state
 * @param sheet   Sheet definition to unload
 * @return        VRAM_OK or error code
 */
vram_error_t retro_vram_assets_unload_sheet(vram_assets_t *assets,
                                             const vram_sheet_def_t *sheet);

/**
 * Mark a sheet unloaded (ignores ref count).
 * This does not reclaim its allocation; reset the manager to rewind regions.
 * 
 * @param assets  Asset manager state
 * @param sheet   Sheet definition to evict
 * @return        VRAM_OK or error code
 */
vram_error_t retro_vram_assets_evict_sheet(vram_assets_t *assets,
                                            const vram_sheet_def_t *sheet);

/**
 * Check if a sheet is currently loaded in VRAM.
 * 
 * @param assets  Asset manager state
 * @param sheet   Sheet definition to check
 * @return        1 if loaded, 0 if not
 */
int retro_vram_assets_is_loaded(const vram_assets_t *assets,
                                 const vram_sheet_def_t *sheet);

/*============================================================================
 * ASSET LOOKUP
 *============================================================================*/

/**
 * Get VRAM offset for a specific asset within a loaded sheet.
 * 
 * @param assets      Asset manager state
 * @param sheet       Sheet definition (must be loaded)
 * @param asset_index Index within sheet (0 to count-1)
 * @return            VRAM offset, or 0xFFFF if not loaded
 */
uint16_t retro_vram_assets_get_offset(const vram_assets_t *assets,
                                       const vram_sheet_def_t *sheet,
                                       uint8_t asset_index);

/**
 * Get VRAM offset for the MIRRORED version of a sprite.
 * Only valid for sheets with type VRAM_ASSET_SPRITE_MIRROR.
 * 
 * @param assets      Asset manager state
 * @param sheet       Sheet definition (must be SPRITE_MIRROR type)
 * @param asset_index Index within sheet (0 to count-1)
 * @return            VRAM offset for mirrored sprite, or 0xFFFF if not loaded
 * 
 * Example usage:
 *   uint16_t normal_offset = retro_vram_assets_get_offset(&assets, &player_sheet, 0);
 *   uint16_t flipped_offset = retro_vram_assets_get_mirror_offset(&assets, &player_sheet, 0);
 *   
 *   if (facing_left) {
 *       modex_sprite_blit_aligned(dest, flipped_offset, stride);
 *   } else {
 *       modex_sprite_blit_aligned(dest, normal_offset, stride);
 *   }
 */
uint16_t retro_vram_assets_get_mirror_offset(const vram_assets_t *assets,
                                              const vram_sheet_def_t *sheet,
                                              uint8_t asset_index);

/**
 * Update last-used timestamp (for LRU eviction).
 * Call when an asset is rendered.
 * 
 * @param assets  Asset manager state
 * @param sheet   Sheet that was used
 */
void retro_vram_assets_touch(vram_assets_t *assets,
                              const vram_sheet_def_t *sheet);

/*============================================================================
 * SCRATCH ALLOCATION
 *============================================================================*/

/**
 * Allocate a scratch slot for background saving (aligned sprites, 4 bytes/row).
 * Use this for sprites that are always 16-pixel aligned (no x_offset).
 * 
 * @param assets  Asset manager state
 * @param size    Size of scratch slot (must match sprite size)
 * @return        VRAM offset, or 0xFFFF if full
 */
uint16_t retro_vram_assets_alloc_scratch(vram_assets_t *assets,
                                          vram_asset_size_t size);

/**
 * Allocate a scratch slot for precise sprites (5 bytes/row for 16x16).
 * Use this for sprites with x_offset (sub-pixel positioning).
 * The extra byte handles pel pan overflow when sprite isn't 16-pixel aligned.
 *
 * @param assets  Asset manager state
 * @param size    Size of scratch slot (only VRAM_SIZE_16x16 supported)
 * @return        VRAM offset, or 0xFFFF if full
 */
uint16_t retro_vram_assets_alloc_scratch_precise(vram_assets_t *assets,
                                                  vram_asset_size_t size);

/**
 * Free a scratch slot.
 * Note: In strided mode, scratch slots cannot be individually freed.
 * Use retro_vram_assets_reset_scratch() to free all.
 * 
 * @param assets  Asset manager state
 * @param offset  VRAM offset from alloc_scratch
 */
void retro_vram_assets_free_scratch(vram_assets_t *assets,
                                     uint16_t offset);

/**
 * Reset all scratch allocations.
 * Call at frame start or level transition.
 * 
 * @param assets  Asset manager state
 */
void retro_vram_assets_reset_scratch(vram_assets_t *assets);

/*============================================================================
 * LEVEL INTEGRATION
 *============================================================================*/

/**
 * Mark loaded sheets not used by the new level as unloaded.
 * This does not load incoming sheets or reclaim allocation space.
 * 
 * @param assets    Asset manager state
 * @param old_level Previous level ID (0xFF for none)
 * @param new_level New level ID
 * @return          Number of sheets marked unloaded
 */
int retro_vram_assets_on_level_change(vram_assets_t *assets,
                                       uint8_t old_level,
                                       uint8_t new_level);

/**
 * Reserved for future automatic level-based loading.
 * The current implementation does not register or modify the sheet.
 * 
 * @param assets     Asset manager state
 * @param sheet      Sheet definition
 * @param level_mask Bitmask of levels (1 << level_id)
 */
void retro_vram_assets_bind_to_level(vram_assets_t *assets,
                                      const vram_sheet_def_t *sheet,
                                      uint8_t level_mask);

/*============================================================================
 * FRAME UPDATE
 *============================================================================*/

/**
 * Advance the frame counter used by sheet timestamps.
 * Automatic LRU eviction is not implemented.
 * 
 * @param assets  Asset manager state
 */
void retro_vram_assets_frame_update(vram_assets_t *assets);

/*============================================================================
 * QUERY / DEBUG
 *============================================================================*/

/**
 * Get available VRAM space for tiles.
 * 
 * @param assets  Asset manager state
 * @return        Bytes available
 */
uint16_t retro_vram_assets_free_tile_space(const vram_assets_t *assets);

/**
 * Get available VRAM space for sprites.
 * 
 * @param assets  Asset manager state
 * @return        Bytes available
 */
uint16_t retro_vram_assets_free_sprite_space(const vram_assets_t *assets);

/**
 * Get total required VRAM columns/bytes for a sheet.
 * Use this to calculate SPRITE_COLS/TILE_COLS before configure_regions.
 * 
 * @param sheet   Sheet definition
 * @param mode    Storage mode (VRAM_MODE_PACKED or VRAM_MODE_STRIDED)
 * @return        Total bytes/columns required by this sheet
 */
uint16_t retro_vram_sheet_required_space(const vram_sheet_def_t *sheet, uint8_t mode);

/**
 * Calculate total required space for multiple sheets.
 * Convenience function to sum up space for all planned sheets.
 * 
 * Example:
 *   const vram_sheet_def_t *sprite_sheets[] = {
 *       &player_sheet, &bullet_sheet, &enemy_sheet, NULL
 *   };
 *   uint16_t sprite_cols = retro_vram_sheets_total_space(sprite_sheets, VRAM_MODE_STRIDED);
 *   retro_vram_assets_configure_regions(&assets, tile_cols, sprite_cols, scratch_cols);
 * 
 * @param sheets  NULL-terminated array of sheet pointers
 * @param mode    Storage mode
 * @return        Total bytes/columns required by all sheets
 */
uint16_t retro_vram_sheets_total_space(const vram_sheet_def_t **sheets, uint8_t mode);

/**
 * Validate that all sheets will fit in configured regions.
 * Call after configure_regions to verify sheets will fit.
 * Returns detailed error information if validation fails.
 * 
 * @param assets       Asset manager state  
 * @param sheets       NULL-terminated array of sheet pointers to validate
 * @param error_sheet  Output: pointer to first sheet that doesn't fit (or NULL)
 * @param required     Output: total space required
 * @param available    Output: total space available
 * @return             VRAM_OK if all fit, VRAM_ERR_NO_SPACE otherwise
 */
vram_error_t retro_vram_assets_validate_sheets(
    const vram_assets_t *assets,
    const vram_sheet_def_t **sheets,
    const vram_sheet_def_t **error_sheet,
    uint16_t *required,
    uint16_t *available);

/**
 * Get number of loaded sheets.
 * 
 * @param assets  Asset manager state
 * @return        Sheet count
 */
uint8_t retro_vram_assets_loaded_count(const vram_assets_t *assets);

/**
 * Print debug info about VRAM allocation state.
 * 
 * @param assets  Asset manager state
 */
void retro_vram_assets_debug_print(const vram_assets_t *assets);

/*============================================================================
 * SIZE CALCULATION HELPERS
 *============================================================================*/

/**
 * Get VRAM bytes needed for one tile of given size.
 * 
 * @param size  Asset size
 * @param mode  Storage mode (packed or strided)
 * @return      Bytes needed (column width for strided, total for packed)
 */
uint16_t retro_vram_tile_bytes(vram_asset_size_t size, uint8_t mode);

/**
 * Get VRAM bytes needed for one sprite of given size.
 * 
 * @param size  Asset size
 * @param mode  Storage mode
 * @return      Bytes needed
 */
uint16_t retro_vram_sprite_bytes(vram_asset_size_t size, uint8_t mode);

/**
 * Get VRAM bytes needed for one MIRRORED sprite of given size.
 * Returns pixel data + 2 masks (normal + flipped).
 * The blitter reverses pixel read order; only masks need duplication.
 * 
 * @param size  Asset size
 * @param mode  Storage mode
 * @return      Bytes needed (pixels + 2 masks, ~25% overhead vs tile)
 */
uint16_t retro_vram_sprite_mirror_bytes(vram_asset_size_t size, uint8_t mode);

/**
 * Get mask bytes needed for a sprite of given size.
 * Mask = 1 bit per pixel = pixels / 8.
 * 
 * @param size  Asset size
 * @return      Mask bytes (2 for 4×4, 8 for 8×8, 32 for 16×16)
 */
uint16_t retro_vram_mask_bytes(vram_asset_size_t size);

/**
 * Get VRAM bytes needed for one scratch slot of given size.
 * 
 * @param size  Asset size
 * @param mode  Storage mode
 * @return      Bytes needed
 */
uint16_t retro_vram_scratch_bytes(vram_asset_size_t size, uint8_t mode);

/*============================================================================
 * SHEET DEFINITION HELPERS
 *============================================================================*/

/**
 * Create a tile-sheet definition (compile-time helper).
 * 
 * Usage:
 *   static const uint8_t level1_tiles[] = { ... };
 *   static const vram_sheet_def_t level1_tilesheet = 
 *       VRAM_TILESHEET("level1", VRAM_SIZE_16x16, 64, level1_tiles);
 */
#define VRAM_TILESHEET(sheet_name, sheet_size, sheet_count, sheet_data) \
    { .name = sheet_name,                                               \
      .type = VRAM_ASSET_TILE,                                          \
      .size = sheet_size,                                               \
      .count = sheet_count,                                             \
      .data = sheet_data,                                               \
      .transparent = 0,                                                 \
      .level_mask = 0,                                                  \
      .assets = ((void*)0) }

/**
 * Create a sprite-sheet definition.
 * 
 * Usage:
 *   static const uint8_t player_sprites[] = { ... };
 *   static const vram_sheet_def_t player_sheet = 
 *       VRAM_SPRITESHEET("player", VRAM_SIZE_16x16, 8, player_sprites, 0);
 */
#define VRAM_SPRITESHEET(sheet_name, sheet_size, sheet_count, sheet_data, trans) \
    { .name = sheet_name,                                                         \
      .type = VRAM_ASSET_SPRITE,                                                  \
      .size = sheet_size,                                                         \
      .count = sheet_count,                                                       \
      .data = sheet_data,                                                         \
      .transparent = trans,                                                       \
      .level_mask = 0,                                                            \
      .assets = ((void*)0) }

/**
 * Create a MIRRORED sprite-sheet definition.
 * Use for sprites that need horizontal flipping (characters, enemies).
 * 
 * Data format: [pixel_data][normal_mask][flipped_mask]
 *   - pixel_data: 256 bytes for 16×16 (1 byte per pixel)
 *   - normal_mask: 32 bytes (1 bit per pixel)
 *   - flipped_mask: 32 bytes (bit-reversed mask for horizontal flip)
 * 
 * Total per 16×16 sprite: 256 + 32 + 32 = 320 bytes (+25% vs tile)
 * 
 * The blitter reverses pixel read order for flipping, so pixel data
 * is NOT duplicated - only the mask needs pre-mirroring.
 * 
 * Usage:
 *   static const uint8_t player_sprites[] = { ... }; // pixel + 2 masks
 *   static const vram_sheet_def_t player_sheet = 
 *       VRAM_SPRITESHEET_MIRROR("player", VRAM_SIZE_16x16, 8, player_sprites, 0);
 *   
 *   // In game code:
 *   uint16_t offset = facing_right 
 *       ? retro_vram_assets_get_offset(&assets, &player_sheet, frame)
 *       : retro_vram_assets_get_mirror_offset(&assets, &player_sheet, frame);
 */
#define VRAM_SPRITESHEET_MIRROR(sheet_name, sheet_size, sheet_count, sheet_data, trans) \
    { .name = sheet_name,                                                                \
      .type = VRAM_ASSET_SPRITE_MIRROR,                                                  \
      .size = sheet_size,                                                                \
      .count = sheet_count,                                                              \
      .data = sheet_data,                                                                \
      .transparent = trans,                                                              \
      .level_mask = 0,                                                                   \
      .assets = ((void*)0) }

#ifdef __cplusplus
}
#endif

#endif /* RETRO_VRAM_ASSETS_H */
