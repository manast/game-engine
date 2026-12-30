/*
 * Retro Game Engine - Low-Level Keyboard Handler
 * 
 * Provides direct keyboard state polling via custom INT 9h handler.
 * Features:
 * - Simultaneous key detection (multiple keys at once)
 * - Instant key state (no BIOS buffer delays)
 * - No dependency on key repeat settings
 * - Edge detection (key just pressed/released this frame)
 *
 * Usage:
 *   retro_keyboard_init();
 *   
 *   while (game_running) {
 *       retro_keyboard_update();  // Call once per frame
 *       
 *       if (retro_key_down(KEY_LEFT) && retro_key_down(KEY_UP)) {
 *           // Diagonal movement!
 *       }
 *       if (retro_key_pressed(KEY_SPACE)) {
 *           // Fire! (only triggers once per press)
 *       }
 *       if (retro_key_down(KEY_ESC)) {
 *           break;
 *       }
 *   }
 *   
 *   retro_keyboard_shutdown();
 */
#ifndef RETRO_KEYBOARD_H
#define RETRO_KEYBOARD_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * SCAN CODES - IBM PC/AT keyboard
 * ============================================================================
 * These are hardware scan codes, NOT ASCII values.
 * Extended keys (arrows, etc.) send 0xE0 prefix + scan code.
 */

/* Row 1: Function keys */
#define KEY_ESC         0x01
#define KEY_1           0x02
#define KEY_2           0x03
#define KEY_3           0x04
#define KEY_4           0x05
#define KEY_5           0x06
#define KEY_6           0x07
#define KEY_7           0x08
#define KEY_8           0x09
#define KEY_9           0x0A
#define KEY_0           0x0B
#define KEY_MINUS       0x0C
#define KEY_EQUALS      0x0D
#define KEY_BACKSPACE   0x0E
#define KEY_TAB         0x0F

/* Row 2: QWERTY */
#define KEY_Q           0x10
#define KEY_W           0x11
#define KEY_E           0x12
#define KEY_R           0x13
#define KEY_T           0x14
#define KEY_Y           0x15
#define KEY_U           0x16
#define KEY_I           0x17
#define KEY_O           0x18
#define KEY_P           0x19
#define KEY_LBRACKET    0x1A
#define KEY_RBRACKET    0x1B
#define KEY_ENTER       0x1C
#define KEY_CTRL        0x1D    /* Left Ctrl */

/* Row 3: ASDF */
#define KEY_A           0x1E
#define KEY_S           0x1F
#define KEY_D           0x20
#define KEY_F           0x21
#define KEY_G           0x22
#define KEY_H           0x23
#define KEY_J           0x24
#define KEY_K           0x25
#define KEY_L           0x26
#define KEY_SEMICOLON   0x27
#define KEY_QUOTE       0x28
#define KEY_TILDE       0x29
#define KEY_LSHIFT      0x2A

/* Row 4: ZXCV */
#define KEY_BACKSLASH   0x2B
#define KEY_Z           0x2C
#define KEY_X           0x2D
#define KEY_C           0x2E
#define KEY_V           0x2F
#define KEY_B           0x30
#define KEY_N           0x31
#define KEY_M           0x32
#define KEY_COMMA       0x33
#define KEY_PERIOD      0x34
#define KEY_SLASH       0x35
#define KEY_RSHIFT      0x36

/* Row 5: Space row */
#define KEY_PRINTSCREEN 0x37    /* Also numpad * */
#define KEY_ALT         0x38    /* Left Alt */
#define KEY_SPACE       0x39
#define KEY_CAPSLOCK    0x3A

/* Function keys */
#define KEY_F1          0x3B
#define KEY_F2          0x3C
#define KEY_F3          0x3D
#define KEY_F4          0x3E
#define KEY_F5          0x3F
#define KEY_F6          0x40
#define KEY_F7          0x41
#define KEY_F8          0x42
#define KEY_F9          0x43
#define KEY_F10         0x44
#define KEY_F11         0x57
#define KEY_F12         0x58

/* Numpad */
#define KEY_NUMLOCK     0x45
#define KEY_SCROLLLOCK  0x46
#define KEY_NUMPAD7     0x47
#define KEY_NUMPAD8     0x48
#define KEY_NUMPAD9     0x49
#define KEY_NUMPAD_MINUS 0x4A
#define KEY_NUMPAD4     0x4B
#define KEY_NUMPAD5     0x4C
#define KEY_NUMPAD6     0x4D
#define KEY_NUMPAD_PLUS 0x4E
#define KEY_NUMPAD1     0x4F
#define KEY_NUMPAD2     0x50
#define KEY_NUMPAD3     0x51
#define KEY_NUMPAD0     0x52
#define KEY_NUMPAD_DOT  0x53

/* Extended keys (0xE0 prefix handled internally) */
/* These use codes 0x80+ in our internal table */
#define KEY_UP          0x80    /* Extended: 0xE0 0x48 */
#define KEY_DOWN        0x81    /* Extended: 0xE0 0x50 */
#define KEY_LEFT        0x82    /* Extended: 0xE0 0x4B */
#define KEY_RIGHT       0x83    /* Extended: 0xE0 0x4D */
#define KEY_INSERT      0x84    /* Extended: 0xE0 0x52 */
#define KEY_DELETE      0x85    /* Extended: 0xE0 0x53 */
#define KEY_HOME        0x86    /* Extended: 0xE0 0x47 */
#define KEY_END         0x87    /* Extended: 0xE0 0x4F */
#define KEY_PAGEUP      0x88    /* Extended: 0xE0 0x49 */
#define KEY_PAGEDOWN    0x89    /* Extended: 0xE0 0x51 */
#define KEY_RCTRL       0x8A    /* Extended: 0xE0 0x1D */
#define KEY_RALT        0x8B    /* Extended: 0xE0 0x38 */
#define KEY_NUMPAD_ENTER 0x8C   /* Extended: 0xE0 0x1C */
#define KEY_NUMPAD_SLASH 0x8D   /* Extended: 0xE0 0x35 */

/* Common game aliases */
#define KEY_FIRE        KEY_SPACE
#define KEY_JUMP        KEY_SPACE
#define KEY_PAUSE       KEY_P
#define KEY_QUIT        KEY_ESC

/* ============================================================================
 * API FUNCTIONS
 * ============================================================================ */

/*
 * Initialize keyboard handler.
 * Installs custom INT 9h handler, saves original BIOS handler.
 * MUST be called before using any keyboard functions.
 * MUST call retro_keyboard_shutdown() before program exit!
 */
void retro_keyboard_init(void);

/*
 * Shutdown keyboard handler.
 * Restores original BIOS INT 9h handler.
 * MUST be called before program exit or system will crash!
 */
void retro_keyboard_shutdown(void);

/*
 * Publish keyboard edges latched by the interrupt handler.
 * Call once per frame BEFORE checking key states. Presses and releases that
 * occur entirely between frames are retained until this call.
 */
void retro_keyboard_update(void);

/*
 * Check if a key is currently held down.
 * @param scancode  Key scan code (KEY_* constant)
 * @return          Non-zero if key is pressed, 0 if released
 */
int retro_key_down(uint8_t scancode);

/*
 * Check if a key was just pressed this frame.
 * Only returns true on the first frame the key is held.
 * Useful for single-action triggers (fire, jump, menu select).
 * @param scancode  Key scan code (KEY_* constant)
 * @return          Non-zero if key was just pressed, 0 otherwise
 */
int retro_key_pressed(uint8_t scancode);

/*
 * Check if a key was just released this frame.
 * Only returns true on the first frame the key is up after being held.
 * Useful for detecting key release events.
 * @param scancode  Key scan code (KEY_* constant)
 * @return          Non-zero if key was just released, 0 otherwise
 */
int retro_key_released(uint8_t scancode);

/*
 * Clear all key states.
 * Useful after screen transitions to prevent phantom inputs.
 */
void retro_keyboard_clear(void);

/*
 * Get the last key that was pressed (for text input, debug).
 * Returns 0 if no new key since last call.
 * @return  Scan code of last pressed key, or 0
 */
uint8_t retro_keyboard_last_key(void);

/*
 * Check if any key is currently pressed.
 * @return  Non-zero if any key is down, 0 if no keys pressed
 */
int retro_keyboard_any_key(void);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_KEYBOARD_H */
