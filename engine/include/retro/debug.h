/**
 * Debug utilities for the Retro Game Engine.
 * 
 * Provides:
 * - Serial port logging (for DOSBox serial1=stdio)
 * - Visual debug indicators (palette color flashing)
 * 
 * Visual debugging uses palette index 1 to flash colors indicating
 * sprite/actor update states. This is extremely useful for diagnosing
 * sprite rendering, visibility, and background save/restore issues.
 */
#ifndef RETRO_DEBUG_H
#define RETRO_DEBUG_H

#include "retro/base_types.h"

/* ============================================================================
 * Debug Mode Control
 * ============================================================================ */

/**
 * Debug flags that can be combined with bitwise OR.
 */
typedef enum {
    RETRO_DEBUG_NONE          = 0x00,   /* All debug features disabled */
    RETRO_DEBUG_VISUAL        = 0x01,   /* Enable visual indicators (color flash) */
    RETRO_DEBUG_SERIAL        = 0x02,   /* Enable serial port logging */
    RETRO_DEBUG_VERBOSE       = 0x04,   /* Extra verbose serial output */
    RETRO_DEBUG_ALL           = 0xFF    /* All debug features enabled */
} retro_debug_flags_t;

/**
 * Enable or disable debug features globally.
 * Can combine flags: retro_debug_enable(RETRO_DEBUG_VISUAL | RETRO_DEBUG_SERIAL)
 */
void retro_debug_enable(uint8_t flags);

/**
 * Disable specific debug features.
 */
void retro_debug_disable(uint8_t flags);

/**
 * Check if a debug feature is enabled.
 * Returns non-zero if enabled.
 */
uint8_t retro_debug_is_enabled(uint8_t flag);

/* ============================================================================
 * Visual Debug - Palette Color Flashing
 * ============================================================================ */

/**
 * Predefined colors for visual debugging.
 * Each color has a semantic meaning for debugging sprite states.
 */
typedef enum {
    RETRO_DEBUG_COLOR_GREEN  = 0,   /* ACTOR_UPDATE_DRAW - sprite entering screen */
    RETRO_DEBUG_COLOR_RED    = 1,   /* ACTOR_UPDATE_RESTORE - sprite exiting screen */
    RETRO_DEBUG_COLOR_YELLOW = 2,   /* ACTOR_UPDATE_MOVE - sprite moved/scrolled */
    RETRO_DEBUG_COLOR_BLUE   = 3,   /* ACTOR_UPDATE_NONE - no action (idle) */
    RETRO_DEBUG_COLOR_CYAN   = 4,   /* Custom: tile streaming occurred */
    RETRO_DEBUG_COLOR_MAGENTA= 5,   /* Custom: collision detected */
    RETRO_DEBUG_COLOR_WHITE  = 6,   /* Custom: generic event */
    RETRO_DEBUG_COLOR_ORANGE = 7    /* Custom: warning/unusual state */
} retro_debug_color_t;

/**
 * Flash palette index 1 to a debug color.
 * Only has effect if RETRO_DEBUG_VISUAL is enabled.
 * 
 * Usage in game loop:
 *   retro_debug_flash_actor_state(update_action);
 * 
 * Or for custom events:
 *   retro_debug_flash_color(RETRO_DEBUG_COLOR_CYAN);
 */
void retro_debug_flash_color(retro_debug_color_t color);

/**
 * Flash palette based on actor update action.
 * Automatically maps ACTOR_UPDATE_* values to appropriate colors.
 * Only has effect if RETRO_DEBUG_VISUAL is enabled.
 * 
 * @param update_action  Value from retro_actor_update_visibility()
 */
void retro_debug_flash_actor_state(uint8_t update_action);

/**
 * Restore palette index 1 to its original color.
 * Call this after the debug visualization period (e.g., end of frame).
 * 
 * @param r  Original red value (0-63)
 * @param g  Original green value (0-63)
 * @param b  Original blue value (0-63)
 */
void retro_debug_restore_palette(uint8_t r, uint8_t g, uint8_t b);

/**
 * Flash a specific palette index (not just index 1).
 * Useful for debugging specific sprites that use different palette entries.
 * 
 * @param index  Palette index (0-255 for Mode X, 0-15 for Mode 0Dh)
 * @param color  Debug color to flash
 */
void retro_debug_flash_palette(uint8_t index, retro_debug_color_t color);

/* ============================================================================
 * Serial Port Debug Logging
 * ============================================================================ */

#define RETRO_DEBUG_COM1_BASE       0x3F8
#define RETRO_DEBUG_SERIAL_DIV_115200   1
#define RETRO_DEBUG_SERIAL_DIV_57600    2
#define RETRO_DEBUG_SERIAL_DIV_38400    3
#define RETRO_DEBUG_SERIAL_DIV_19200    6
#define RETRO_DEBUG_SERIAL_DIV_9600    12

/**
 * Initialize serial port for debug output.
 * Configure DOSBox with: serial1=stdio
 */
void retro_debug_serial_init(uint16_t divisor);

/**
 * Write a single character to serial port.
 */
void retro_debug_serial_putc(char ch);

/**
 * Write a null-terminated string to serial port.
 */
void retro_debug_serial_write(const char *str);

/**
 * Write a 16-bit hex value to serial port.
 */
void retro_debug_serial_write_hex16(uint16_t value);

/**
 * Conditional serial logging (only if RETRO_DEBUG_SERIAL enabled).
 */
void retro_debug_log(const char *str);

/**
 * Log with hex value (only if RETRO_DEBUG_SERIAL enabled).
 */
void retro_debug_log_hex(const char *prefix, uint16_t value);

#endif /* RETRO_DEBUG_H */
