/**
 * @file compiled_sprite.h
 * @brief Compiled Sprites - Self-Modifying Code Sprite Renderer
 *
 * Compiled sprites convert sprite pixel data into executable machine code
 * at load time. Instead of reading pixels from VRAM cache, the sprite
 * becomes a sequence of MOV instructions with pixel values as immediates.
 *
 * Sprite Format:
 * - Color 0 = transparent (no code generated)
 * - Non-zero colors = solid (MOV instruction generated)
 * - Per-plane storage: Plane 0, then Plane 1, etc.
 * - 16x16 sprite = 64 bytes/plane × 4 planes = 256 bytes
 *
 * Benefits:
 * - No VRAM reads during rendering
 * - No mask checks (transparent pixels = no code)
 * - Word coalescing for consecutive solid pixels
 * - 3-10x faster than traditional blitting
 *
 * Trade-offs:
 * - ~200-500 bytes of code per sprite frame (smaller without masks!)
 * - Code must be in RAM (not ROM)
 * - Sprite data is "baked" - can't palette-shift at runtime
 *
 * Usage:
 *   // At load time:
 *   compiled_sprite_t sprite;
 *   retro_compile_sprite(&sprite, sprite_data, code_buffer, COMPILED_SPRITE_16x16);
 *
 *   // At draw time:
 *   retro_draw_compiled_sprite(&sprite, dest_vram, screen_stride);
 */

#ifndef RETRO_COMPILED_SPRITE_H
#define RETRO_COMPILED_SPRITE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Sprite size options
 */
typedef enum {
    COMPILED_SPRITE_16x16 = 0,
    COMPILED_SPRITE_8x8   = 1,
    COMPILED_SPRITE_32x32 = 2
} compiled_sprite_size_t;

/**
 * Compiled sprite structure
 *
 * Contains far pointers to generated code for each plane.
 * The code is called with:
 *   DI = destination VRAM offset
 *   DX = screen stride
 *   ES = 0xA000 (VGA segment)
 */
typedef struct {
    uint8_t __far *code[4];     /**< Code pointer for each plane */
    uint16_t code_size[4];      /**< Size of generated code per plane */
    uint16_t total_size;        /**< Total code size (all planes) */
    uint8_t width;              /**< Sprite width in pixels */
    uint8_t height;             /**< Sprite height in pixels */
} compiled_sprite_t;

/**
 * Compile a sprite into executable code.
 *
 * @param sprite      Output: compiled sprite structure
 * @param sprite_data Input: sprite pixel data (per-plane, no mask)
 *                    Format: [p0, p1, p2, p3] × rows, per plane
 *                    Color 0 = transparent, non-zero = solid
 *                    16x16: 64 bytes/plane × 4 = 256 bytes total
 * @param code_buffer Output buffer for generated code (must be in RAM)
 *                    Size needed: ~200-500 bytes for 16x16 sprite
 * @param size        Sprite dimensions
 * @return            Total bytes of code generated
 */
uint16_t retro_compile_sprite(
    compiled_sprite_t *sprite,
    const uint8_t __far *sprite_data,
    uint8_t __far *code_buffer,
    compiled_sprite_size_t size
);

/**
 * Draw a compiled sprite.
 *
 * Sets up Map Mask for each plane and calls the generated code.
 * Must be called with ES = 0xA000.
 *
 * @param sprite        Compiled sprite to draw
 * @param dest_vram     Destination VRAM offset
 * @param screen_stride Screen stride in bytes
 */
void retro_draw_compiled_sprite(
    const compiled_sprite_t *sprite,
    uint16_t dest_vram,
    uint16_t screen_stride
);

/**
 * Draw compiled sprite for a single plane.
 *
 * Lower-level function - caller must set Map Mask.
 *
 * @param code          Pointer to generated code for this plane
 * @param dest_vram     Destination VRAM offset
 * @param screen_stride Screen stride in bytes
 */
void retro_draw_compiled_sprite_plane(
    const uint8_t __far *code,
    uint16_t dest_vram,
    uint16_t screen_stride
);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_COMPILED_SPRITE_H */
