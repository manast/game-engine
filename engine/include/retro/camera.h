/*
 * camera.h - Modern camera system for 2D scrolling games
 *
 * Features:
 * - Multiple follow modes (instant, smooth, dead zone, look-ahead)
 * - Independent movement (auto-scroll, manual control)
 * - Effects (screen shake, smooth damp)
 * - World bounds clamping
 * - Integer math only (DOS-compatible)
 *
 * The camera produces scroll_x/scroll_y values that feed into
 * the tilemap and viewport systems.
 *
 * Usage:
 *   retro_camera_t camera;
 *   retro_camera_init(&camera, SCREEN_WIDTH, SCREEN_HEIGHT);
 *   retro_camera_set_bounds(&camera, 0, 0, world_width, world_height);
 *   retro_camera_set_target(&camera, &player_x, &player_y);
 *   retro_camera_set_mode(&camera, CAMERA_MODE_SMOOTH);
 *
 *   // Game loop:
 *   retro_camera_update(&camera);
 *   retro_modex_tilemap_set_scroll(&tilemap, camera.x, camera.y);
 */

#ifndef RETRO_CAMERA_H
#define RETRO_CAMERA_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * CAMERA FOLLOW MODES
 *============================================================================*/

typedef enum {
    /* No target tracking - manual control only */
    CAMERA_MODE_MANUAL = 0,
    
    /* Instant snap to target (classic NES-style) */
    CAMERA_MODE_INSTANT,
    
    /* Smooth interpolation toward target (modern feel) */
    CAMERA_MODE_SMOOTH,
    
    /* Dead zone - target can move within zone without camera moving */
    CAMERA_MODE_DEADZONE,
    
    /* Look-ahead - camera leads in direction of movement */
    CAMERA_MODE_LOOKAHEAD,
    
    /* Auto-scroll - constant velocity, ignores target (shmup-style) */
    CAMERA_MODE_AUTOSCROLL,
    
    /* Platformer - smooth X follow, Y only updates when grounded */
    CAMERA_MODE_PLATFORMER,
    
    /* Shmup - auto-scroll on primary axis, constrained follow on secondary */
    CAMERA_MODE_SHMUP
} retro_camera_mode_t;

/*============================================================================
 * SHAKE CONFIGURATION
 *============================================================================*/

/*
 * Shake types for different visual effects
 */
typedef enum {
    SHAKE_TYPE_RANDOM = 0,  /* Random displacement each frame */
    SHAKE_TYPE_SINE,        /* Sinusoidal oscillation (smooth) */
    SHAKE_TYPE_DECAY        /* Starts strong, decays to zero */
} retro_shake_type_t;

/*
 * Screen shake parameters
 */
typedef struct {
    int16_t intensity;      /* Maximum displacement in pixels */
    uint16_t duration;      /* Frames remaining */
    uint16_t frequency;     /* Oscillation speed (for SINE type) */
    retro_shake_type_t type;
    uint8_t shake_x;        /* Shake horizontally? */
    uint8_t shake_y;        /* Shake vertically? */
} retro_shake_t;

/*============================================================================
 * CAMERA CONFIGURATION
 *============================================================================*/

/*
 * Dead zone configuration (rectangular area where target can move freely)
 */
typedef struct {
    int16_t left;           /* Pixels from screen left edge */
    int16_t right;          /* Pixels from screen right edge */
    int16_t top;            /* Pixels from screen top edge */
    int16_t bottom;         /* Pixels from screen bottom edge */
} retro_deadzone_t;

/*
 * Shmup mode configuration
 * Primary axis auto-scrolls, secondary axis follows target within constraints.
 *
 * For vertical shmup (scrolling up): scroll_vertical=1
 *   - Y auto-scrolls at scroll_speed
 *   - X follows player within ±horizontal_slack pixels from center
 *
 * For horizontal shmup (scrolling right): scroll_vertical=0
 *   - X auto-scrolls at scroll_speed  
 *   - Y follows player within ±vertical_slack pixels from center
 */
typedef struct {
    int16_t scroll_speed;       /* Auto-scroll velocity (8.8 fixed point) */
    int16_t horizontal_slack;   /* Max X deviation from center (pixels) */
    int16_t vertical_slack;     /* Max Y deviation from center (pixels) */
    uint8_t follow_speed;       /* How fast secondary axis follows (1-16) */
    uint8_t scroll_vertical;    /* 1=vertical shmup, 0=horizontal shmup */
} retro_shmup_config_t;

/*
 * Sway configuration - permanent gentle oscillation on an axis.
 * Creates visual interest in shmups where the background slowly drifts.
 */
typedef struct {
    int16_t amplitude_x;    /* Max horizontal sway (pixels, 0=disabled) */
    int16_t amplitude_y;    /* Max vertical sway (pixels, 0=disabled) */
    uint16_t period;        /* Frames per full oscillation cycle (e.g., 512) */
} retro_sway_config_t;

/*
 * Look-ahead configuration
 */
typedef struct {
    int16_t distance_x;     /* Max look-ahead distance horizontal */
    int16_t distance_y;     /* Max look-ahead distance vertical */
    uint8_t speed;          /* How fast to reach look-ahead (1-16, 16=instant) */
} retro_lookahead_t;

/*============================================================================
 * MAIN CAMERA STRUCTURE
 *============================================================================*/

typedef struct {
    /* Current camera position (output - use these for scrolling) */
    int16_t x;              /* Scroll X (top-left of viewport) */
    int16_t y;              /* Scroll Y (top-left of viewport) */
    
    /* Viewport dimensions */
    uint16_t width;
    uint16_t height;
    
    /* Target tracking */
    const int16_t *target_x;    /* Pointer to target's X (NULL = no target) */
    const int16_t *target_y;    /* Pointer to target's Y (NULL = no target) */
    int16_t offset_x;           /* Offset from target center (e.g., -16 to center sprite) */
    int16_t offset_y;
    
    /* World bounds (camera cannot scroll past these) */
    int16_t bounds_min_x;
    int16_t bounds_min_y;
    int16_t bounds_max_x;
    int16_t bounds_max_y;
    uint8_t use_bounds;
    
    /* Current mode */
    retro_camera_mode_t mode;
    
    /* Smooth follow parameters */
    uint8_t smooth_speed;       /* 1-16: 1=slowest, 16=instant (lerp factor) */
    
    /* Dead zone config */
    retro_deadzone_t deadzone;
    
    /* Look-ahead config */
    retro_lookahead_t lookahead;
    int16_t lookahead_x;        /* Current look-ahead offset */
    int16_t lookahead_y;
    int16_t prev_target_x;      /* Previous target pos (for direction detection) */
    int16_t prev_target_y;
    
    /* Auto-scroll velocity (pixels per frame, 8.8 fixed point) */
    int16_t auto_vx;            /* Horizontal velocity × 256 */
    int16_t auto_vy;            /* Vertical velocity × 256 */
    int16_t auto_accum_x;       /* Fractional accumulator */
    int16_t auto_accum_y;
    
    /* Shmup mode config */
    retro_shmup_config_t shmup;
    int16_t shmup_base_x;       /* Base X position (center of follow range) */
    int16_t shmup_base_y;       /* Base Y position (center of follow range) */
    
    /* Sway - permanent gentle oscillation */
    retro_sway_config_t sway;
    uint16_t sway_phase;        /* Current phase in oscillation (0 to period-1) */
    int16_t sway_offset_x;      /* Current sway displacement */
    int16_t sway_offset_y;
    
    /* Platformer mode state */
    int16_t ground_y;           /* Last Y position when grounded */
    uint8_t is_grounded;        /* Current grounded state (set by game) */
    
    /* Screen shake */
    retro_shake_t shake;
    int16_t shake_offset_x;     /* Current shake displacement */
    int16_t shake_offset_y;
    uint16_t shake_timer;       /* For sine oscillation */
    
    /* Internal state */
    int16_t target_cam_x;       /* Where camera wants to be (before shake) */
    int16_t target_cam_y;
    uint8_t initialized;
    
    /* Random seed for shake (simple LCG) */
    uint16_t rng_state;
} retro_camera_t;

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

/*
 * Initialize camera with viewport dimensions.
 * Sets default mode to CAMERA_MODE_INSTANT.
 */
void retro_camera_init(retro_camera_t *cam, uint16_t width, uint16_t height);

/*
 * Reset camera to initial state (keeps configuration)
 */
void retro_camera_reset(retro_camera_t *cam);

/*============================================================================
 * TARGET TRACKING
 *============================================================================*/

/*
 * Set the target position pointers.
 * Camera will track these values automatically.
 * Pass NULL to disable tracking.
 *
 * @param target_x  Pointer to target's world X coordinate
 * @param target_y  Pointer to target's world Y coordinate
 */
void retro_camera_set_target(retro_camera_t *cam,
                             const int16_t *target_x,
                             const int16_t *target_y);

/*
 * Set offset from target center.
 * Use this to center sprites (e.g., offset_x = -8 for 16px wide sprite)
 */
void retro_camera_set_offset(retro_camera_t *cam, int16_t offset_x, int16_t offset_y);

/*============================================================================
 * CAMERA MODE
 *============================================================================*/

/*
 * Set the camera follow mode
 */
void retro_camera_set_mode(retro_camera_t *cam, retro_camera_mode_t mode);

/*
 * Configure smooth follow speed (1-16)
 * 1 = very slow/floaty, 8 = medium, 16 = nearly instant
 */
void retro_camera_set_smooth_speed(retro_camera_t *cam, uint8_t speed);

/*
 * Configure dead zone (for CAMERA_MODE_DEADZONE)
 * Values are pixels from each edge of the screen.
 *
 * Example: For a 64x48 pixel dead zone in center of 320x200:
 *   left = (320-64)/2 = 128
 *   right = 128
 *   top = (200-48)/2 = 76
 *   bottom = 76
 */
void retro_camera_set_deadzone(retro_camera_t *cam,
                               int16_t left, int16_t right,
                               int16_t top, int16_t bottom);

/*
 * Configure look-ahead (for CAMERA_MODE_LOOKAHEAD)
 *
 * @param distance_x  Max horizontal look-ahead (pixels)
 * @param distance_y  Max vertical look-ahead (pixels)
 * @param speed       How fast to reach look-ahead position (1-16)
 */
void retro_camera_set_lookahead(retro_camera_t *cam,
                                int16_t distance_x, int16_t distance_y,
                                uint8_t speed);

/*
 * Configure auto-scroll velocity (for CAMERA_MODE_AUTOSCROLL)
 * Values are in 8.8 fixed point (256 = 1 pixel per frame)
 *
 * Examples:
 *   vx = 128   → 0.5 pixels/frame (30 pixels/second at 60fps)
 *   vx = 256   → 1 pixel/frame (60 pixels/second)
 *   vx = 512   → 2 pixels/frame (120 pixels/second)
 */
void retro_camera_set_autoscroll(retro_camera_t *cam, int16_t vx, int16_t vy);

/*============================================================================
 * PLATFORMER MODE
 *============================================================================*/

/*
 * Set grounded state (for CAMERA_MODE_PLATFORMER)
 * When grounded=1, camera updates Y target to current player Y.
 * When grounded=0, camera Y stays locked to last ground position.
 *
 * Call this each frame with the player's ground state:
 *   retro_camera_set_grounded(&cam, result.on_ground);
 */
void retro_camera_set_grounded(retro_camera_t *cam, uint8_t grounded);

/*============================================================================
 * SHMUP MODE
 *============================================================================*/

/*
 * Configure shmup mode (for CAMERA_MODE_SHMUP)
 *
 * SHMUP (shoot 'em up) mode combines auto-scrolling on one axis with
 * constrained follow on the other axis. The player moves freely on screen
 * while the camera auto-scrolls through the level.
 *
 * Vertical shmup (scroll_vertical=1):
 *   - Camera Y auto-scrolls at scroll_speed (negative = upward)
 *   - Camera X follows player within ±horizontal_slack of center
 *   - Good for vertical shooters with limited horizontal scroll room
 *
 * Horizontal shmup (scroll_vertical=0):
 *   - Camera X auto-scrolls at scroll_speed (positive = rightward)
 *   - Camera Y follows player within ±vertical_slack of center
 *
 * IMPORTANT: For balanced scrolling (equal room in both directions),
 * use retro_camera_calc_shmup_start() after this to get centered positions.
 *
 * @param scroll_speed      8.8 fixed point velocity on scroll axis
 *                          (e.g., 128 = 0.5 px/frame, 256 = 1 px/frame)
 * @param horizontal_slack  Max X deviation before camera follows (pixels)
 * @param vertical_slack    Max Y deviation before camera follows (pixels)
 * @param follow_speed      How fast secondary axis follows (1=slow, 16=fast)
 * @param scroll_vertical   1=vertical scroll (Y auto), 0=horizontal (X auto)
 */
void retro_camera_set_shmup(retro_camera_t *cam,
                            int16_t scroll_speed,
                            int16_t horizontal_slack,
                            int16_t vertical_slack,
                            uint8_t follow_speed,
                            uint8_t scroll_vertical);

/* Get fixed-point scroll position for shmup mode (8.8 fixed). */
void retro_camera_get_shmup_scroll_fixed(const retro_camera_t *cam,
                                         int32_t *out_x_fp,
                                         int32_t *out_y_fp);

/*
 * Calculate centered starting positions for SHMUP mode.
 *
 * For balanced scrolling (equal scroll room left/right or up/down), both
 * the camera and player must start at specific positions. This function
 * calculates those positions based on the scroll range and sprite size.
 *
 * The centering math (for vertical shmup with horizontal follow):
 *   1. Camera starts at center of scroll range: camera_x = max_scroll_x / 2
 *   2. shmup_base_x (world center) = camera_x + screen_width/2
 *   3. Player sprite CENTER must be at screen center (screen_width/2)
 *   4. Player left edge = screen_width/2 - sprite_width/2
 *   5. Camera offset = sprite_width/2 so camera tracks sprite center
 *
 * For scroll_vertical=0 (horizontal shmup), the same logic applies to Y axis.
 *
 * USAGE EXAMPLE:
 *   int16_t cam_x, cam_y, player_x, player_y;
 *   
 *   // Configure SHMUP mode first
 *   retro_camera_set_shmup(&camera, -128, 16, 0, 2, 1);
 *   
 *   // Get centered starting positions
 *   retro_camera_calc_shmup_start(&camera, max_scroll_x, max_scroll_y,
 *                                  16, 16, &cam_x, &cam_y, &player_x, &player_y);
 *   
 *   // Apply positions
 *   retro_camera_set_position(&camera, cam_x, cam_y);
 *   player_screen_x = player_x;
 *   player_screen_y = player_y;
 *   
 *   // Set up camera tracking with sprite center offset
 *   player_world_x = player_screen_x + camera.x;  // Update each frame!
 *   retro_camera_set_target(&camera, &player_world_x, NULL);
 *   retro_camera_set_offset(&camera, 8, 0);  // Half sprite width
 *
 * @param cam               Camera (must have set_shmup called first)
 * @param max_scroll_x      Maximum X scroll from tilemap
 * @param max_scroll_y      Maximum Y scroll from tilemap  
 * @param sprite_width      Player sprite width in pixels
 * @param sprite_height     Player sprite height in pixels
 * @param out_camera_x      Output: initial camera X position
 * @param out_camera_y      Output: initial camera Y position
 * @param out_player_x      Output: initial player SCREEN X position
 * @param out_player_y      Output: initial player SCREEN Y position
 */
void retro_camera_calc_shmup_start(const retro_camera_t *cam,
                                   int16_t max_scroll_x,
                                   int16_t max_scroll_y,
                                   int16_t sprite_width,
                                   int16_t sprite_height,
                                   int16_t *out_camera_x,
                                   int16_t *out_camera_y,
                                   int16_t *out_player_x,
                                   int16_t *out_player_y);

/*============================================================================
 * SWAY (Permanent Oscillation)
 *============================================================================*/

/*
 * Configure gentle permanent oscillation on camera position.
 * Creates visual interest as background slowly drifts back and forth.
 * Sway is applied AFTER mode-specific positioning but BEFORE shake.
 *
 * Use case: Vertical shmup with horizontal sway for floating-in-space feel.
 *
 * @param amplitude_x   Max horizontal sway in pixels (0=disabled)
 * @param amplitude_y   Max vertical sway in pixels (0=disabled)
 * @param period        Frames per complete oscillation (e.g., 512 for ~8 sec at 60fps)
 */
void retro_camera_set_sway(retro_camera_t *cam,
                           int16_t amplitude_x,
                           int16_t amplitude_y,
                           uint16_t period);

/*
 * Disable sway oscillation.
 */
void retro_camera_clear_sway(retro_camera_t *cam);

/*============================================================================
 * WORLD BOUNDS
 *============================================================================*/

/*
 * Set world bounds that camera cannot scroll past.
 * Camera will clamp to keep viewport within these bounds.
 *
 * @param min_x, min_y  Top-left corner of world
 * @param max_x, max_y  Bottom-right corner of world
 */
void retro_camera_set_bounds(retro_camera_t *cam,
                             int16_t min_x, int16_t min_y,
                             int16_t max_x, int16_t max_y);

/*
 * Disable bounds clamping (allow camera to scroll anywhere)
 */
void retro_camera_clear_bounds(retro_camera_t *cam);

/*============================================================================
 * SCREEN SHAKE
 *============================================================================*/

/*
 * Start a screen shake effect
 *
 * @param intensity  Maximum displacement in pixels
 * @param duration   Duration in frames
 * @param type       Shake pattern (RANDOM, SINE, DECAY)
 */
void retro_camera_shake(retro_camera_t *cam,
                        int16_t intensity,
                        uint16_t duration,
                        retro_shake_type_t type);

/*
 * Start directional shake (X and/or Y)
 */
void retro_camera_shake_ex(retro_camera_t *cam,
                           int16_t intensity_x, int16_t intensity_y,
                           uint16_t duration,
                           retro_shake_type_t type);

/*
 * Stop any active shake immediately
 */
void retro_camera_shake_stop(retro_camera_t *cam);

/*
 * Check if camera is currently shaking
 */
int retro_camera_is_shaking(const retro_camera_t *cam);

/*============================================================================
 * MANUAL CONTROL
 *============================================================================*/

/*
 * Set camera position directly (bypasses target tracking)
 * Best used with CAMERA_MODE_MANUAL
 */
void retro_camera_set_position(retro_camera_t *cam, int16_t x, int16_t y);

/*
 * Move camera by delta (adds to current position)
 */
void retro_camera_move(retro_camera_t *cam, int16_t dx, int16_t dy);

/*
 * Instantly snap camera to target (if set)
 * Useful for level transitions or cutscenes
 */
void retro_camera_snap_to_target(retro_camera_t *cam);

/*============================================================================
 * UPDATE
 *============================================================================*/

/*
 * Update camera position based on mode and target.
 * Call once per frame, after updating target position.
 *
 * This updates cam->x and cam->y which can then be used for:
 *   retro_modex_tilemap_set_scroll(&tilemap, cam->x, cam->y);
 *   retro_viewport_set_position(&viewport, cam->x, cam->y);
 */
void retro_camera_update(retro_camera_t *cam);

/*============================================================================
 * UTILITIES
 *============================================================================*/

/*
 * Convert world coordinates to screen coordinates relative to camera
 */
void retro_camera_world_to_screen(const retro_camera_t *cam,
                                  int16_t world_x, int16_t world_y,
                                  int16_t *screen_x, int16_t *screen_y);

/*
 * Check if a rectangle is visible on screen
 */
int retro_camera_rect_visible(const retro_camera_t *cam,
                              int16_t x, int16_t y,
                              uint16_t width, uint16_t height);

/*
 * Get camera center position in world coordinates
 */
void retro_camera_get_center(const retro_camera_t *cam,
                             int16_t *center_x, int16_t *center_y);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_CAMERA_H */
