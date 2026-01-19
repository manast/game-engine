/*
 * Mode X Game Loop Architecture
 * =============================
 * 
 * This document explains the frame timing and subsystem coordination for
 * Mode X games with scrolling backgrounds and sprites.
 * 
 * FRAME TIMELINE
 * ==============
 * 
 * Each frame (60Hz = 16.67ms) is divided into critical sections:
 * 
 * ┌─────────────────────────────────────────────────────────────────────────┐
 * │ VBLANK PERIOD (~1.3ms)                                                  │
 * │ ┌─────────────────────────────────────────────────────────────────────┐ │
 * │ │ 1. Apply scroll registers (CRTC) - MUST be here!                    │ │
 * │ │    - Set Start Address (CRTC 0x0C/0x0D)                             │ │
 * │ │    - Set Pel Panning (AC 0x13)                                      │ │
 * │ │    If done during display, causes tearing!                          │ │
 * │ └─────────────────────────────────────────────────────────────────────┘ │
 * │ ┌─────────────────────────────────────────────────────────────────────┐ │
 * │ │ 2. Restore sprite backgrounds (top→bottom)                         │ │
 * │ │    Write Mode 1 copy from scratch VRAM to screen.                   │ │
 * │ │    Must complete before beam reaches sprite positions!              │ │
 * │ └─────────────────────────────────────────────────────────────────────┘ │
 * │ ┌─────────────────────────────────────────────────────────────────────┐ │
 * │ │ 3. Save new backgrounds (top→bottom)                                │ │
 * │ │    Write Mode 1 copy from screen to scratch VRAM.                   │ │
 * │ │    Captures current background (tiles + overlapping sprites).       │ │
 * │ └─────────────────────────────────────────────────────────────────────┘ │
 * │ ┌─────────────────────────────────────────────────────────────────────┐ │
 * │ │ 4. Draw sprites (top→bottom)                                        │ │
 * │ │    Blits from VRAM cache with transparency masking.                 │ │
 * │ │    Racing the beam - must finish row before beam reaches it!        │ │
 * │ └─────────────────────────────────────────────────────────────────────┘ │
 * └─────────────────────────────────────────────────────────────────────────┘
 * 
 * ┌─────────────────────────────────────────────────────────────────────────┐
 * │ DISPLAY PERIOD (~15.4ms)                                                │
 * │ ┌─────────────────────────────────────────────────────────────────────┐ │
 * │ │ 5. Process input                                                    │ │
 * │ │    Keyboard, joystick, etc.                                         │ │
 * │ └─────────────────────────────────────────────────────────────────────┘ │
 * │ ┌─────────────────────────────────────────────────────────────────────┐ │
 * │ │ 6. Update game logic                                                │ │
 * │ │    Player movement, AI, physics, collision detection.               │ │
 * │ └─────────────────────────────────────────────────────────────────────┘ │
 * │ ┌─────────────────────────────────────────────────────────────────────┐ │
 * │ │ 7. Stream tiles (safe - new tiles are off-screen)                   │ │
 * │ │    Draw new columns/rows to circular buffer.                        │ │
 * │ │    These tiles won't be visible until NEXT frame's scroll.          │ │
 * │ └─────────────────────────────────────────────────────────────────────┘ │
 * │ ┌─────────────────────────────────────────────────────────────────────┐ │
 * │ │ 8. Sort sprites by Y                                                │ │
 * │ │    Prepare for next frame's top→bottom rendering.                   │ │
 * │ └─────────────────────────────────────────────────────────────────────┘ │
 * └─────────────────────────────────────────────────────────────────────────┘
 * 
 * 
 * VRAM LAYOUT (Mode X 320×200, Horizontal Scroller)
 * =================================================
 * 
 * Total: 64KB × 4 planes = 256KB, but we address only 64KB at 0xA000.
 * Effective storage per address = 4 bytes (one per plane).
 * 
 * With stride 168 (84 primary + 84 mirror):
 * 
 * 0x0000 ┌──────────────────────────────────────────┐
 *        │ SCROLL BUFFER                            │
 *        │ 168 bytes/row × 200 rows = 33,600 bytes  │
 *        │                                          │
 *        │ ┌───────────────┬───────────────┐        │
 *        │ │   PRIMARY     │    MIRROR     │ ←row 0 │
 *        │ │  (84 bytes)   │  (84 bytes)   │        │
 *        │ ├───────────────┼───────────────┤        │
 *        │ │               │               │ ←row 1 │
 *        │ :     ...       :     ...       :        │
 *        │ :               :               :        │
 *        │ ├───────────────┼───────────────┤        │
 *        │ │               │               │ ←row 199│
 *        │ └───────────────┴───────────────┘        │
 * 0x8340 ├──────────────────────────────────────────┤
 *        │ SPRITE SCRATCH (Background Saves)        │
 *        │ ~12KB for sprite background restore      │
 *        │                                          │
 *        │ Each 16×16 sprite background = 64 bytes  │
 *        │ Can store ~190 sprite backgrounds        │
 * 0xB000 ├──────────────────────────────────────────┤
 *        │ TILE CACHE                               │
 *        │ ~20KB for tile graphics                  │
 *        │                                          │
 *        │ Each 16×16 tile = 64 bytes (packed)      │
 *        │ Can cache ~320 tiles                     │
 * 0xFFFF └──────────────────────────────────────────┘
 * 
 * Note: Sprite graphics can be stored in tile cache area.
 * Games typically have 50-150 unique tiles/sprites.
 * 
 * 
 * SUBSYSTEM RESPONSIBILITIES
 * ==========================
 * 
 * SCROLL SUBSYSTEM (modex_scroll.h)
 * - Manages circular tile buffer
 * - Tracks scroll position and tile boundaries
 * - Streams new columns/rows as needed
 * - Sets CRTC/pel pan registers
 * 
 * FRAME SUBSYSTEM (modex_frame.h)
 * - Coordinates timing between subsystems
 * - Manages sprite instances for current frame
 * - Handles background save/restore
 * - Sorts sprites by Y coordinate
 * - Calls scroll apply/update at correct times
 * 
 * SPRITE CACHE (future: modex_sprite.h)
 * - Manages sprite graphics in VRAM cache
 * - Handles sprite upload/eviction
 * - Provides blitter interface
 * 
 * 
 * GAME CODE PATTERN
 * =================
 * 
 * ```c
 * int main(void) {
 *     // Initialize subsystems
 *     retro_modex_scroll_init(&scroll_cfg, &layout, &scroll);
 *     retro_modex_frame_init(&frame, &scroll);
 *     
 *     // Fill initial screen
 *     retro_modex_scroll_fill_buffer(&scroll);
 *     
 *     while (!done) {
 *         // === GAME LOGIC (safe - not time critical) ===
 *         handle_input();
 *         update_player(&player);
 *         update_enemies(enemies, enemy_count);
 *         update_scroll(&scroll, player.x, player.y);
 *         
 *         // Submit sprites for this frame
 *         retro_modex_frame_add_sprite(&frame, player.sprite_id,
 *                                      player.x - scroll.x,
 *                                      player.y - scroll.y, 0);
 *         for (i = 0; i < enemy_count; i++) {
 *             retro_modex_frame_add_sprite(&frame, enemies[i].sprite_id,
 *                                          enemies[i].x - scroll.x,
 *                                          enemies[i].y - scroll.y, 0);
 *         }
 *         
 *         // === EXECUTE FRAME (handles all timing) ===
 *         retro_modex_frame_execute(&frame);
 *     }
 *     
 *     retro_modex_scroll_shutdown();
 *     return 0;
 * }
 * ```
 * 
 * 
 * WHY TOP-TO-BOTTOM ORDER?
 * ========================
 * 
 * The VGA beam scans top-to-bottom. By processing sprites in Y order:
 * 
 * 1. RESTORE: We restore the top background first, which is displayed first.
 *    By the time we restore lower sprites, the beam hasn't reached them yet.
 * 
 * 2. SAVE: We save top backgrounds first (they'll be overwritten by sprites).
 *    The beam is still at the top, so we have time before it reaches bottom.
 * 
 * 3. DRAW: We draw top sprites first. The beam displays them correctly.
 *    Lower sprites are drawn before the beam reaches their position.
 * 
 * This "racing the beam" technique was used extensively on Amiga, Atari ST,
 * and arcade hardware. It allows more sprites than VBLANK alone would permit.
 * 
 * 
 * TIMING BUDGET (VGA 320×200, 70Hz)
 * =================================
 * 
 * Frame period: 14.28ms (70Hz)
 * VBLANK: ~1.3ms (45 scanlines × 31.8µs)
 * Display: ~6.4ms (200 scanlines × 31.8µs)
 * Overscan: ~6.5ms (remaining time)
 * 
 * In VBLANK alone, at 8MHz 286:
 * - ~10,400 cycles available
 * - Write Mode 1 copy: ~10 cycles/byte
 * - Can copy ~1KB during VBLANK
 * 
 * With beam racing, effective sprite budget:
 * - Top-of-screen sprites: Must be done in VBLANK
 * - Middle sprites: ~3ms extra time
 * - Bottom sprites: ~6ms extra time
 * - Total effective: 20-30 sprites (depending on size)
 */
