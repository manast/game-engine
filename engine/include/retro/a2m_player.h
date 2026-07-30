/*
 * Retro Game Engine - Adlib Tracker II Player API
 *
 * Plays .A2M music files through OPL2/OPL3 FM synthesis hardware.
 * Supports AT2 file format versions 12-14 (LZH compression).
 *
 * The player is timer-driven (PIT IRQ 0) for accurate playback timing.
 * It can coexist with the Sound Blaster MOD player:
 *   - OPL3 handles FM music (this player)
 *   - Sound Blaster handles PCM sound effects (mod_player)
 *
 * Usage:
 *   #include <retro/a2m_player.h>
 *
 *   // Initialize OPL and player
 *   retro_a2m_init(0x388);     // Standard OPL port
 *
 *   // Load and play an A2M file
 *   retro_a2m_load("MUSIC.A2M");
 *   retro_a2m_play();
 *
 *   // In game loop: nothing needed - playback is interrupt-driven
 *   while (game_running) {
 *       // Query position for synchronization:
 *       uint8_t pos = retro_a2m_get_position();
 *       uint8_t row = retro_a2m_get_row();
 *   }
 *
 *   retro_a2m_stop();
 *   retro_a2m_unload();
 *   retro_a2m_shutdown();
 */
#ifndef RETRO_A2M_PLAYER_H
#define RETRO_A2M_PLAYER_H

#include <stdint.h>
#include <retro/a2m_types.h>
#include <retro/opl.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * ERROR CODES
 *============================================================================*/

#define A2M_OK                  0
#define A2M_ERR_NO_OPL          1   /* No OPL chip detected */
#define A2M_ERR_FILE_NOT_FOUND  2   /* File not found */
#define A2M_ERR_BAD_FORMAT      3   /* Not a valid A2M file */
#define A2M_ERR_BAD_VERSION     4   /* Unsupported file version */
#define A2M_ERR_BAD_CRC         5   /* CRC-32 check failed */
#define A2M_ERR_DECOMPRESS      6   /* Decompression failed */
#define A2M_ERR_NO_MEMORY       7   /* Insufficient memory */
#define A2M_ERR_ALREADY_INIT    8   /* Already initialized */
#define A2M_ERR_NOT_INIT        9   /* Not initialized */
#define A2M_ERR_NOT_LOADED      10  /* No song loaded */

/*============================================================================
 * INITIALIZATION
 *============================================================================*/

/**
 * Initialize the A2M player and OPL hardware.
 *
 * Detects OPL2/OPL3, resets all channels, prepares player state.
 * Must be called before any other a2m functions.
 *
 * @param opl_port  OPL base port (0x388 standard, 0 for auto-detect)
 * @return          A2M_OK on success, A2M_ERR_NO_OPL if no chip found
 */
int retro_a2m_init(uint16_t opl_port);

/**
 * Shut down the A2M player.
 *
 * Stops playback, restores timer interrupt, silences OPL, frees resources.
 * Call this before program exit or when switching audio modes.
 */
void retro_a2m_shutdown(void);

/*============================================================================
 * FILE LOADING
 *============================================================================*/

/**
 * Load an A2M file from disk.
 *
 * Reads the file, validates header and CRC, decompresses song data
 * and pattern data. Supports A2M versions 12-14 (LZH compression).
 *
 * The previous song (if any) is automatically unloaded.
 *
 * @param filename  Path to .A2M file
 * @return          A2M_OK on success, error code on failure
 */
int retro_a2m_load(const char *filename);

/**
 * Load an A2M file from a memory buffer.
 *
 * Useful when the file is already loaded (e.g., from a WAD/PAK archive).
 *
 * @param data      Pointer to A2M file data in memory
 * @param size      Size of the data in bytes
 * @return          A2M_OK on success, error code on failure
 */
int retro_a2m_load_mem(const uint8_t *data, uint32_t size);

/**
 * Unload the current song and free its memory.
 */
void retro_a2m_unload(void);

/*============================================================================
 * PLAYBACK CONTROL
 *============================================================================*/

/**
 * Start playback of the loaded song.
 *
 * Installs the PIT timer interrupt handler for automatic playback.
 * Playback starts from the beginning or from the last set position.
 *
 * @return  A2M_OK on success, A2M_ERR_NOT_LOADED if no song loaded
 */
int retro_a2m_play(void);

/**
 * Stop playback.
 *
 * Silences all OPL channels and stops the timer interrupt.
 * The current position is preserved for resume.
 */
void retro_a2m_stop(void);

/**
 * Pause or resume playback.
 *
 * When paused, the timer keeps running but no new rows are processed.
 * OPL channels are silenced on pause and restored on resume.
 *
 * @param paused    1 to pause, 0 to resume
 */
void retro_a2m_set_paused(uint8_t paused);

/**
 * Set whether the song should loop when reaching the end.
 *
 * @param loop      1 to enable looping, 0 for one-shot playback
 */
void retro_a2m_set_looping(uint8_t loop);

/*============================================================================
 * POSITION CONTROL
 *============================================================================*/

/**
 * Set the playback position.
 *
 * @param order     Pattern order position (0-127)
 * @param row       Row within the pattern (0 to patt_len-1)
 */
void retro_a2m_set_position(uint8_t order, uint8_t row);

/**
 * Get the current pattern order position.
 *
 * @return  Current order position (0-127)
 */
uint8_t retro_a2m_get_position(void);

/**
 * Get the current row within the pattern.
 *
 * @return  Current row (0 to patt_len-1)
 */
uint8_t retro_a2m_get_row(void);

/**
 * Get the current pattern number being played.
 *
 * @return  Pattern number (0-127)
 */
uint8_t retro_a2m_get_pattern(void);

/*============================================================================
 * VOLUME CONTROL
 *============================================================================*/

/**
 * Set the global volume.
 *
 * @param volume    Volume level (0-63, where 63 is maximum)
 */
void retro_a2m_set_volume(uint8_t volume);

/**
 * Get the current global volume.
 *
 * @return  Volume level (0-63)
 */
uint8_t retro_a2m_get_volume(void);

/*============================================================================
 * STATUS QUERIES
 *============================================================================*/

/**
 * Check if a song is currently playing.
 *
 * @return  1 if playing, 0 if stopped or paused
 */
uint8_t retro_a2m_is_playing(void);

/**
 * Check if the player is paused.
 *
 * @return  1 if paused, 0 if playing or stopped
 */
uint8_t retro_a2m_is_paused(void);

/**
 * Check if a song is loaded.
 *
 * @return  1 if a song is loaded, 0 otherwise
 */
uint8_t retro_a2m_is_loaded(void);

/**
 * Get the OPL chip type detected.
 *
 * @return  OPL_TYPE_OPL2, OPL_TYPE_OPL3, or OPL_TYPE_NONE
 */
uint8_t retro_a2m_get_opl_type(void);

/**
 * Get the song name from the loaded A2M file.
 *
 * @return  Pointer to song name string, or NULL if no song loaded
 */
const char *retro_a2m_get_song_name(void);

/**
 * Get the composer name from the loaded A2M file.
 *
 * @return  Pointer to composer string, or NULL if no song loaded
 */
const char *retro_a2m_get_composer(void);

/**
 * Get the current playback speed (ticks per row).
 *
 * @return  Speed value (1-31)
 */
uint8_t retro_a2m_get_speed(void);

/**
 * Get the current tempo (timer rate).
 *
 * @return  Tempo value
 */
uint8_t retro_a2m_get_tempo(void);

/*============================================================================
 * ADVANCED: LOW-LEVEL ACCESS
 *============================================================================*/

/**
 * Get a pointer to the player state for advanced queries.
 * The returned pointer is valid until shutdown or unload.
 *
 * @return  Pointer to player state, or NULL
 */
const a2m_player_state_t *retro_a2m_get_state(void);

/**
 * Get a pointer to the OPL driver for direct register access.
 * Useful for sound effects layered on top of music.
 *
 * @return  Pointer to OPL state, or NULL
 */
retro_opl_t *retro_a2m_get_opl(void);

/**
 * Advance the player by one tick.
 *
 * This entry point is used by the timer ISR. The current public lifecycle
 * does not provide a polling-mode start operation: retro_a2m_play() installs
 * the ISR, while retro_a2m_stop() clears the playing state. Do not call this
 * from the main loop during interrupt-driven playback.
 */
void retro_a2m_tick(void);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_A2M_PLAYER_H */
