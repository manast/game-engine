/**
 * Debug Visual Utilities
 * 
 * Provides palette color flashing for debugging sprite/actor states.
 * Uses palette index 1 to indicate:
 *   - GREEN:  ACTOR_UPDATE_DRAW (sprite entering screen)
 *   - RED:    ACTOR_UPDATE_RESTORE (sprite exiting screen)  
 *   - YELLOW: ACTOR_UPDATE_MOVE (sprite moved/scrolled)
 *   - BLUE:   ACTOR_UPDATE_NONE (no action needed)
 */

#include <conio.h>
#include "retro/debug.h"
#include "retro/actor.h"

/* ============================================================================
 * Global Debug State
 * ============================================================================ */

static uint8_t g_debug_flags = RETRO_DEBUG_NONE;

/* RGB values for debug colors (0-63 range for VGA DAC) */
static const uint8_t g_debug_colors[][3] = {
    /* RETRO_DEBUG_COLOR_GREEN */   { 0, 63, 0 },
    /* RETRO_DEBUG_COLOR_RED */     { 63, 0, 0 },
    /* RETRO_DEBUG_COLOR_YELLOW */  { 63, 63, 0 },
    /* RETRO_DEBUG_COLOR_BLUE */    { 16, 32, 48 },
    /* RETRO_DEBUG_COLOR_CYAN */    { 0, 63, 63 },
    /* RETRO_DEBUG_COLOR_MAGENTA */ { 63, 0, 63 },
    /* RETRO_DEBUG_COLOR_WHITE */   { 63, 63, 63 },
    /* RETRO_DEBUG_COLOR_ORANGE */  { 63, 32, 0 }
};

#define DEBUG_COLOR_COUNT (sizeof(g_debug_colors) / sizeof(g_debug_colors[0]))

/* ============================================================================
 * Debug Mode Control
 * ============================================================================ */

void retro_debug_enable(uint8_t flags)
{
    g_debug_flags |= flags;
}

void retro_debug_disable(uint8_t flags)
{
    g_debug_flags &= ~flags;
}

uint8_t retro_debug_is_enabled(uint8_t flag)
{
    return (g_debug_flags & flag) != 0;
}

/* ============================================================================
 * Visual Debug - Palette Color Flashing
 * ============================================================================ */

void retro_debug_flash_color(retro_debug_color_t color)
{
    if (!(g_debug_flags & RETRO_DEBUG_VISUAL)) {
        return;
    }
    
    if ((uint8_t)color >= DEBUG_COLOR_COUNT) {
        return;
    }
    
    /* Set palette index 1 to the debug color */
    outp(0x3C8, 1);  /* Palette index 1 */
    outp(0x3C9, g_debug_colors[color][0]);  /* Red */
    outp(0x3C9, g_debug_colors[color][1]);  /* Green */
    outp(0x3C9, g_debug_colors[color][2]);  /* Blue */
}

void retro_debug_flash_actor_state(uint8_t update_action)
{
    retro_debug_color_t color;
    
    if (!(g_debug_flags & RETRO_DEBUG_VISUAL)) {
        return;
    }
    
    switch (update_action) {
        case ACTOR_UPDATE_DRAW:
            color = RETRO_DEBUG_COLOR_GREEN;
            break;
        case ACTOR_UPDATE_RESTORE:
            color = RETRO_DEBUG_COLOR_RED;
            break;
        case ACTOR_UPDATE_MOVE:
            color = RETRO_DEBUG_COLOR_YELLOW;
            break;
        case ACTOR_UPDATE_NONE:
        default:
            color = RETRO_DEBUG_COLOR_BLUE;
            break;
    }
    
    retro_debug_flash_color(color);
}

void retro_debug_restore_palette(uint8_t r, uint8_t g, uint8_t b)
{
    if (!(g_debug_flags & RETRO_DEBUG_VISUAL)) {
        return;
    }
    
    outp(0x3C8, 1);  /* Palette index 1 */
    outp(0x3C9, r);
    outp(0x3C9, g);
    outp(0x3C9, b);
}

void retro_debug_flash_palette(uint8_t index, retro_debug_color_t color)
{
    if (!(g_debug_flags & RETRO_DEBUG_VISUAL)) {
        return;
    }
    
    if ((uint8_t)color >= DEBUG_COLOR_COUNT) {
        return;
    }
    
    outp(0x3C8, index);
    outp(0x3C9, g_debug_colors[color][0]);
    outp(0x3C9, g_debug_colors[color][1]);
    outp(0x3C9, g_debug_colors[color][2]);
}

/* ============================================================================
 * Conditional Logging
 * ============================================================================ */

void retro_debug_log(const char *str)
{
    if (g_debug_flags & RETRO_DEBUG_SERIAL) {
        retro_debug_serial_write(str);
    }
}

void retro_debug_log_hex(const char *prefix, uint16_t value)
{
    if (!(g_debug_flags & RETRO_DEBUG_SERIAL)) {
        return;
    }
    
    if (prefix) {
        retro_debug_serial_write(prefix);
    }
    retro_debug_serial_write_hex16(value);
    retro_debug_serial_write("\n");
}
