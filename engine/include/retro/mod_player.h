/*
 * Retro Game Engine - MOD Music Player
 *
 * ProTracker MOD file player with native GUS and Sound Blaster output.
 * Based on SarPlayer (1996) - ported from x86 assembly to C.
 *
 * Supports:
 *   - 4/6/8 channel MOD files (M.K., 4CHN, 6CHN, 8CHN, FLT4, FLT8)
 *   - Full ProTracker effect set (portamento, vibrato, tremolo, etc.)
 *   - Native Gravis Ultrasound voices with samples in GF1 DRAM
 *   - Sound Blaster 1.x/2.0/Pro/16 via DMA auto-init
 *   - Configurable SB software mixing with linear interpolation
 *   - GUS-first auto selection with Sound Blaster fallback
 *
 * Usage:
 *   #include <retro/mod_player.h>
 *
 *   // Try GUS first, then fall back to Sound Blaster
 *   retro_mod_init(NULL);
 *
 *   // Load and play a MOD file
 *   retro_mod_load("MUSIC.MOD");
 *   retro_mod_play();
 *
 *   // In game loop: service completed DMA halves outside IRQ context
 *   while (game_running) {
 *       retro_mod_service();
 *       // ... game logic, rendering ...
 *       retro_mod_service();
 *       // Query song position for synchronization:
 *       uint8_t pos = retro_mod_get_position();
 *       uint8_t row = retro_mod_get_row();
 *   }
 *
 *   retro_mod_stop();
 *   retro_mod_unload();
 *   retro_mod_shutdown();
 */
#ifndef RETRO_MOD_PLAYER_H
#define RETRO_MOD_PLAYER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * CONSTANTS
 *============================================================================*/

#define MOD_MAX_CHANNELS    8       /* Max channels (4CHN, 6CHN, 8CHN) */
#define MOD_MAX_INSTRUMENTS 31      /* MOD format limit */
#define MOD_MAX_ORDERS      128     /* MOD format limit */
#define MOD_MAX_PATTERNS    256     /* Max pattern count */
#define MOD_ROWS_PER_PATTERN 64     /* Always 64 rows per pattern */

#define MOD_NAME_LENGTH     20      /* Song name (null-terminated) */
#define MOD_INST_NAME_LENGTH 22     /* Instrument name length */

/*============================================================================
 * ERROR CODES
 *============================================================================*/

typedef enum {
    MOD_OK = 0,
    MOD_ERR_NO_SOUNDCARD,       /* Requested audio hardware not detected */
    MOD_ERR_FILE_NOT_FOUND,     /* Could not open MOD file */
    MOD_ERR_INVALID_FORMAT,     /* Not a valid MOD file */
    MOD_ERR_OUT_OF_MEMORY,      /* Not enough DOS memory for samples */
    MOD_ERR_ALREADY_PLAYING,    /* A song is already playing */
    MOD_ERR_NOT_LOADED,         /* No song loaded */
    MOD_ERR_DMA_ALLOC,          /* Could not allocate DMA buffer */
    MOD_ERR_UNSUPPORTED         /* Operation is unsupported by backend */
} mod_error_t;

/*============================================================================
 * CONFIGURATION
 *============================================================================*/

/* Mix-rate presets — pass as config->mix_freq, or 0 for auto-detect */
#define MOD_QUALITY_AUTO    0       /* Benchmark CPU and pick best rate */
#define MOD_QUALITY_XT      5512    /* 8088 4.77 MHz (PC/XT) */
#define MOD_QUALITY_LOWEST  8000    /* 8086 10 MHz / slow XT clones */
#define MOD_QUALITY_LOW     11025   /* 286 8-12 MHz */
#define MOD_QUALITY_MEDIUM  16000   /* 286 25 MHz */
#define MOD_QUALITY_HIGH    22050   /* 386+ (default for fast machines) */
#define MOD_QUALITY_BEST    44100   /* Fast 386+ / 486 */

typedef enum {
    MOD_BACKEND_AUTO = 0,       /* Try GUS, then fall back to Sound Blaster */
    MOD_BACKEND_SB,
    MOD_BACKEND_GUS
} mod_backend_t;

typedef struct {
    uint16_t    sb_base;        /* SB base port (0x220 default, 0=auto) */
    uint8_t     sb_irq;         /* SB IRQ (5 default, 0=auto) */
    uint8_t     sb_dma;         /* SB DMA channel (1 default, 0=auto) */
    uint16_t    mix_freq;       /* Mixing frequency (0=auto-detect via benchmark) */
    uint8_t     stereo;         /* 1=stereo (SB Pro+), 0=mono */
    uint8_t     interpolation;  /* 1=linear interpolation, 0=nearest */
    uint8_t     master_volume;  /* Master volume 0-64 */
    mod_backend_t backend;      /* Output backend (0=AUTO) */
} mod_config_t;

/*============================================================================
 * SONG INFORMATION (read-only, populated after mod_load)
 *============================================================================*/

typedef struct {
    char        name[MOD_NAME_LENGTH + 1];  /* Song name (null-terminated) */
    uint8_t     num_channels;               /* Number of channels (4/6/8) */
    uint8_t     num_patterns;               /* Number of unique patterns */
    uint8_t     song_length;                /* Number of positions in order */
    uint8_t     restart_pos;                /* Restart position */
    uint8_t     order[MOD_MAX_ORDERS];      /* Pattern play order */
} mod_song_info_t;

/*============================================================================
 * CHANNEL STATE (read-only, for visualization)
 *============================================================================*/

typedef struct {
    uint8_t     volume;         /* Current channel volume (0-64) */
    uint16_t    period;         /* Current period (Amiga value) */
    uint8_t     instrument;     /* Current instrument number (1-31) */
    uint8_t     effect_cmd;     /* Last effect command */
    uint8_t     effect_param;   /* Last effect parameter */
} mod_channel_info_t;

/*============================================================================
 * PUBLIC API
 *============================================================================*/

/*
 * Initialize the MOD player and select its output hardware.
 *
 * @param config  Player configuration (NULL for defaults:
 *                GUS-first AUTO selection, then default SB settings)
 * @return        Error code
 */
mod_error_t retro_mod_init(const mod_config_t *config);

/*
 * Shut down the MOD player and restore hardware state.
 * Stops playback if active. Frees DMA buffer.
 * Call this before program exit or retro_modex_shutdown().
 */
void retro_mod_shutdown(void);

/*
 * Load a MOD file from disk.
 * Parses header, instruments, patterns, and loads sample data.
 * Does NOT start playback - call retro_mod_play() for that.
 *
 * @param filename  Path to .MOD file
 * @return          Error code
 */
mod_error_t retro_mod_load(const char *filename);

/*
 * Unload the current MOD file and free sample memory.
 * Stops playback if active.
 */
void retro_mod_unload(void);

/*
 * Start playback of the loaded MOD file. Starts the GF1 timer and voices or
 * the Sound Blaster DMA stream. Call retro_mod_service() regularly from the
 * foreground loop to consume pending ticks or refill completed DMA halves.
 *
 * @return  Error code
 */
mod_error_t retro_mod_play(void);

/*
 * Start the SB mixer for SFX-only output (no MOD music).
 * Use when music is handled by another driver (e.g. RAD/OPL)
 * but you still want Sound Blaster SFX via retro_sfx_play().
 *
 * @return  Error code
 */
mod_error_t retro_mod_play_sfx_only(void);

/*
 * Stop playback and the selected backend's IRQ source. Song position is
 * preserved.
 */
void retro_mod_stop(void);

/*
 * Check if a song is currently playing.
 *
 * @return  1 if playing, 0 if stopped
 */
int retro_mod_is_playing(void);

/* Return the selected output backend, or MOD_BACKEND_AUTO before init. */
mod_backend_t retro_mod_get_backend(void);

/*
 * Consume pending GF1 tracker ticks or refill one completed SB DMA half.
 *
 * Call immediately after retrace-critical presentation work and again before
 * a long rendering phase. Mixing runs with interrupts enabled; only the queue
 * claim is atomic.
 *
 * @return  1 if a half was mixed, 0 if no refill was pending
 */
int retro_mod_service(void);

/*
 * Return the number of GF1 tick publications or SB DMA refill deadlines missed
 * since playback started. A nonzero value means service cadence is too slow;
 * lowering the selected mix rate can additionally help the SB backend.
 */
uint16_t retro_mod_get_refill_overruns(void);

/*
 * Set master volume (0-64).
 * Takes effect immediately.
 */
void retro_mod_set_volume(uint8_t volume);

/*
 * Get song information (populated after retro_mod_load).
 *
 * @param info  Output: song information struct
 */
void retro_mod_get_song_info(mod_song_info_t *info);

/*
 * Get current playback position.
 * Safe to call from game loop (reads volatile state).
 *
 * @return  Current order position (0-127)
 */
uint8_t retro_mod_get_position(void);

/*
 * Get current pattern row.
 *
 * @return  Current row (0-63)
 */
uint8_t retro_mod_get_row(void);

/*
 * Get current pattern number.
 *
 * @return  Pattern number being played
 */
uint8_t retro_mod_get_pattern(void);

/*
 * Get channel state for visualization.
 *
 * @param channel   Channel index (0-based)
 * @param info      Output: channel state
 */
void retro_mod_get_channel_info(uint8_t channel, mod_channel_info_t *info);

/*
 * Set playback position (jump to order).
 *
 * @param position  Order position (0 to song_length-1)
 */
void retro_mod_set_position(uint8_t position);

/*
 * Get the active output frequency. Returns the GF1 output rate on GUS, or the
 * configured/benchmarked software mixing rate on Sound Blaster.
 *
 * @return  Mixing frequency in Hz (11025, 16000, 22050, or 44100)
 */
uint16_t retro_mod_get_mix_freq(void);

/*============================================================================
 * SFX (SOUND EFFECTS) API - SOUND BLASTER BACKEND ONLY
 *
 * Play one-shot or looping sound effects alongside MOD music. Initialize with
 * MOD_BACKEND_SB; native GUS SFX voices are not implemented yet.
 * SFX are mixed on dedicated channels that don't interfere with
 * the MOD pattern engine — music stays fully intact.
 *
 * Samples are raw 8-bit signed PCM (same format as MOD instrument data).
 * Playback frequency is specified directly in Hz.
 *
 * SFX channels are mixed by the same foreground ASM mixer as MOD channels,
 * so each active SFX adds ~8-12% CPU at 22050 Hz on a 286.
 *============================================================================*/

#define MOD_SFX_CHANNELS    4       /* Max simultaneous SFX */
#define MOD_MAX_SFX         32      /* Max registered SFX definitions */

/*
 * Sound effect definition.
 * Register once, play many times.  The data pointer must remain
 * valid for the lifetime of the SFX registration.
 */
typedef struct {
    const uint8_t __far *data;  /* Sample data (8-bit signed PCM) */
    uint16_t    length;         /* Sample length in bytes */
    uint16_t    loop_start;     /* Loop start offset (0xFFFF = no loop) */
    uint16_t    loop_end;       /* Loop end offset   (0xFFFF = no loop) */
    uint16_t    default_freq;   /* Default playback frequency in Hz */
    uint8_t     default_vol;    /* Default volume (0-64) */
} mod_sfx_def_t;

/*============================================================================
 * PROCEDURAL SFX (REAL-TIME SYNTHESIS)
 *
 * Register a synthesis callback instead of static PCM data. The callback
 * generates samples on-the-fly during mixing, using only ~512 bytes of
 * buffer per active channel regardless of sound duration.
 *
 * The callback runs from retro_mod_service(). Keep it deterministic and avoid
 * DOS calls so audio refill deadlines remain bounded.
 *============================================================================*/

#define SFX_SYNTH_STATE_SIZE 16  /* Max bytes of user-defined synth state */
#define MOD_MAX_SYNTH_SFX    4   /* Max registered procedural SFX */

/*
 * Synthesis callback. Fills 'count' signed 8-bit samples into 'buf'.
 * 'state' points to SFX_SYNTH_STATE_SIZE bytes of persistent per-play
 * state (copied from init_state on each retro_sfx_play call).
 * Return: number of samples written. Return < count to end the SFX.
 * WARNING: Runs during DMA refill — integer math only, no DOS/BIOS calls.
 */
typedef uint16_t (*retro_sfx_synth_fn_t)(int8_t __far *buf, uint16_t count,
                                          void *state);

/*
 * Procedural SFX definition.
 * The synth_fn generates samples at sample_rate Hz. The mixer resamples
 * to the output mix frequency automatically.
 */
typedef struct {
    retro_sfx_synth_fn_t synth_fn;                 /* Synthesis function */
    uint8_t     init_state[SFX_SYNTH_STATE_SIZE];  /* State template */
    uint8_t     state_size;                        /* Used bytes (<=16) */
    uint8_t     default_vol;                       /* Volume 0-64 */
    uint16_t    sample_rate;                       /* Synth rate in Hz */
} mod_sfx_synth_def_t;

/*
 * Register a procedural SFX with real-time synthesis.
 * No PCM data needed — the callback generates samples during DMA refill.
 * Memory: ~16 bytes state + 0 bytes PCM per registered sound.
 *
 * @param sfx_id  Slot index (0 to MOD_MAX_SFX-1)
 * @param def     Synth definition (copied internally)
 * @return        MOD_OK on success
 */
mod_error_t retro_sfx_register_synth(uint8_t sfx_id,
                                      const mod_sfx_synth_def_t *def);

/*
 * Register a sound effect for later playback.
 *
 * @param sfx_id    Slot index (0 to MOD_MAX_SFX-1)
 * @param def       SFX definition (copied internally)
 * @return          MOD_OK on success
 */
mod_error_t retro_sfx_register(uint8_t sfx_id, const mod_sfx_def_t *def);

/*
 * Play a registered sound effect.
 * Picks the lowest-priority free SFX channel, or steals the
 * lowest-priority active one if all are busy.
 *
 * @param sfx_id    Registered SFX slot (0 to MOD_MAX_SFX-1)
 * @param volume    Volume override (0-64, or 0 to use default_vol)
 * @param priority  Priority (higher values steal from lower)
 * @param pan       Stereo pan: 0=left, 128=center, 255=right
 * @return          SFX channel index (0-3), or -1 if sfx_id invalid
 */
int8_t retro_sfx_play(uint8_t sfx_id, uint8_t volume,
                       uint8_t priority, uint8_t pan);

/*
 * Play a registered SFX with default volume and center pan.
 * Convenience wrapper around retro_sfx_play().
 *
 * @param sfx_id    Registered SFX slot
 * @param priority  Priority (higher steals from lower)
 * @return          SFX channel index, or -1 on error
 */
int8_t retro_sfx_play_simple(uint8_t sfx_id, uint8_t priority);

/*
 * Stop a specific SFX channel immediately.
 *
 * @param channel   SFX channel index (0 to MOD_SFX_CHANNELS-1)
 */
void retro_sfx_stop(uint8_t channel);

/*
 * Stop all active sound effects.
 */
void retro_sfx_stop_all(void);

/*
 * Check if a specific SFX channel is active.
 *
 * @param channel   SFX channel index (0 to MOD_SFX_CHANNELS-1)
 * @return          1 if playing, 0 if idle
 */
int retro_sfx_is_playing(uint8_t channel);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_MOD_PLAYER_H */
