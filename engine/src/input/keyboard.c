/*
 * Retro Game Engine - Low-Level Keyboard Handler
 * 
 * Custom INT 9h handler for direct keyboard state polling.
 * Replaces BIOS keyboard handling with game-friendly input system.
 */

#include "retro/keyboard.h"
#include <dos.h>
#include <conio.h>
#include <i86.h>

/* ============================================================================
 * HARDWARE CONSTANTS
 * ============================================================================ */
#define KEYBOARD_DATA_PORT      0x60    /* Keyboard data (scan codes) */
#define KEYBOARD_CTRL_PORT      0x61    /* Keyboard controller */
#define PIC_COMMAND_PORT        0x20    /* Programmable Interrupt Controller */
#define PIC_EOI                 0x20    /* End of Interrupt command */

#define KEYBOARD_INTERRUPT      0x09    /* IRQ 1 = INT 9h */

/* Scan code flags */
#define SCANCODE_RELEASE        0x80    /* Bit 7 set = key release */
#define SCANCODE_EXTENDED       0xE0    /* Extended key prefix */
#define SCANCODE_MASK           0x7F    /* Mask off release bit */

/* ============================================================================
 * STATE TABLES
 * ============================================================================
 * The IRQ handler latches press and release edges until the next frame. This
 * preserves a complete tap even when it begins and ends between frame polls.
 */
static volatile uint8_t key_state[32];  /* 256 bits = 32 bytes */
static volatile uint8_t key_pressed_pending[32];
static volatile uint8_t key_released_pending[32];
static uint8_t key_pressed_frame[32];
static uint8_t key_released_frame[32];
static volatile uint8_t last_key;       /* Last pressed key */
static volatile uint8_t extended_flag;  /* E0 prefix received */

/* Original BIOS handler - MUST restore on exit! */
static void (__interrupt __far *old_keyboard_handler)(void);
static int handler_installed = 0;

/* ============================================================================
 * EXTENDED KEY MAPPING
 * ============================================================================
 * Extended keys send 0xE0 prefix followed by a scan code.
 * We map these to our 0x80+ range for unified handling.
 */
static uint8_t map_extended_scancode(uint8_t scancode)
{
    uint8_t code = scancode & SCANCODE_MASK;
    switch (code) {
        case 0x48: return KEY_UP;
        case 0x50: return KEY_DOWN;
        case 0x4B: return KEY_LEFT;
        case 0x4D: return KEY_RIGHT;
        case 0x52: return KEY_INSERT;
        case 0x53: return KEY_DELETE;
        case 0x47: return KEY_HOME;
        case 0x4F: return KEY_END;
        case 0x49: return KEY_PAGEUP;
        case 0x51: return KEY_PAGEDOWN;
        case 0x1D: return KEY_RCTRL;
        case 0x38: return KEY_RALT;
        case 0x1C: return KEY_NUMPAD_ENTER;
        case 0x35: return KEY_NUMPAD_SLASH;
        default:   return code;
    }
}

/* ============================================================================
 * BIT MANIPULATION HELPERS
 * ============================================================================ */
static void set_key_bit(volatile uint8_t *table, uint8_t key)
{
    table[key >> 3] |= (1 << (key & 7));
}

static void clear_key_bit(volatile uint8_t *table, uint8_t key)
{
    table[key >> 3] &= ~(1 << (key & 7));
}

static int get_key_bit(volatile uint8_t *table, uint8_t key)
{
    return (table[key >> 3] >> (key & 7)) & 1;
}

/* ============================================================================
 * INTERRUPT HANDLER
 * ============================================================================
 * This runs on every keyboard hardware interrupt (IRQ 1).
 * Must be fast and not call any DOS/BIOS functions!
 */
static void __interrupt __far keyboard_handler(void)
{
    uint8_t scancode;
    uint8_t key;
    uint8_t ctrl;
    
    /* Read scan code from keyboard controller */
    scancode = inp(KEYBOARD_DATA_PORT);
    
    /* Acknowledge keyboard - toggle bit 7 of port 61h */
    ctrl = inp(KEYBOARD_CTRL_PORT);
    outp(KEYBOARD_CTRL_PORT, ctrl | 0x80);
    outp(KEYBOARD_CTRL_PORT, ctrl & 0x7F);
    
    /* Handle extended key prefix */
    if (scancode == SCANCODE_EXTENDED) {
        extended_flag = 1;
    } else {
        /* Determine key index */
        if (extended_flag) {
            key = map_extended_scancode(scancode);
            extended_flag = 0;
        } else {
            key = scancode & SCANCODE_MASK;
        }
        
        /* Update state and retain each physical edge until frame polling. */
        if (scancode & SCANCODE_RELEASE) {
            if (get_key_bit(key_state, key))
                set_key_bit(key_released_pending, key);
            clear_key_bit(key_state, key);
        } else {
            if (!get_key_bit(key_state, key))
                set_key_bit(key_pressed_pending, key);
            set_key_bit(key_state, key);
            last_key = key;
        }
    }
    
    /* Send End-of-Interrupt to PIC */
    outp(PIC_COMMAND_PORT, PIC_EOI);
}

/* ============================================================================
 * PUBLIC API
 * ============================================================================ */

void retro_keyboard_init(void)
{
    int i;
    
    if (handler_installed) return;
    
    /* Clear state tables */
    for (i = 0; i < 32; i++) {
        key_state[i] = 0;
        key_pressed_pending[i] = 0;
        key_released_pending[i] = 0;
        key_pressed_frame[i] = 0;
        key_released_frame[i] = 0;
    }
    last_key = 0;
    extended_flag = 0;
    
    /* Save original BIOS handler */
    old_keyboard_handler = _dos_getvect(KEYBOARD_INTERRUPT);
    
    /* Install our handler */
    _disable();
    _dos_setvect(KEYBOARD_INTERRUPT, keyboard_handler);
    _enable();
    
    handler_installed = 1;
    
    /* Clear any pending keys in BIOS buffer */
    while (kbhit()) getch();
}

void retro_keyboard_shutdown(void)
{
    if (!handler_installed) return;
    
    /* Restore original BIOS handler */
    _disable();
    _dos_setvect(KEYBOARD_INTERRUPT, old_keyboard_handler);
    _enable();
    
    handler_installed = 0;
}

void retro_keyboard_update(void)
{
    int i;

    _disable();
    for (i = 0; i < 32; i++) {
        key_pressed_frame[i] = key_pressed_pending[i];
        key_released_frame[i] = key_released_pending[i];
        key_pressed_pending[i] = 0;
        key_released_pending[i] = 0;
    }
    _enable();
}

int retro_key_down(uint8_t scancode)
{
    return get_key_bit(key_state, scancode);
}

int retro_key_pressed(uint8_t scancode)
{
    return get_key_bit(key_pressed_frame, scancode);
}

int retro_key_released(uint8_t scancode)
{
    return get_key_bit(key_released_frame, scancode);
}

void retro_keyboard_clear(void)
{
    int i;

    _disable();
    for (i = 0; i < 32; i++) {
        key_state[i] = 0;
        key_pressed_pending[i] = 0;
        key_released_pending[i] = 0;
        key_pressed_frame[i] = 0;
        key_released_frame[i] = 0;
    }
    last_key = 0;
    extended_flag = 0;
    _enable();
}

uint8_t retro_keyboard_last_key(void)
{
    uint8_t key = last_key;
    last_key = 0;
    return key;
}

int retro_keyboard_any_key(void)
{
    int i;
    for (i = 0; i < 32; i++) {
        if (key_state[i]) return 1;
    }
    return 0;
}
