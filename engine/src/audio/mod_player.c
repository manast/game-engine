/*
 * Retro Game Engine - MOD Music Player
 *
 * ProTracker MOD file player ported from SarPlayer (1996 x86 assembly).
 * Implements: MOD loading, pattern playback, ProTracker effects,
 * software mixing with linear interpolation, and SB DMA output.
 *
 * Architecture:
 *   - Interrupt-driven: SB IRQ fires when DMA buffer half completes
 *   - ISR publishes the completed half; retro_mod_service() refills it
 *   - Double-buffered DMA: two halves alternate seamlessly
 *   - All sample data stored via far pointers (large memory model)
 */

#include "retro/mod_player.h"
#include "retro/gus.h"

#include <stddef.h>

#ifdef __WATCOMC__
#include <dos.h>
#include <conio.h>
#include <i86.h>
#include <malloc.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#else
/* Host compilation stub for testing structure sizes */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#define __far
#define inp(p) 0
#define outp(p,v) ((void)0)
#define _dos_getvect(n) ((void(__interrupt __far *)(void))0)
#define _dos_setvect(n,h) ((void)0)
#define _disable() ((void)0)
#define _enable() ((void)0)
#define __interrupt
typedef void (__interrupt __far *isr_t)(void);
#endif

#ifdef __WATCOMC__
static uint16_t mod_irq_save_disable(void);
#pragma aux mod_irq_save_disable = \
    "pushf" \
    "cli"   \
    "pop ax" \
    value [ax] \
    modify [];
#else
static uint16_t mod_irq_save_disable(void)
{
    return 0x0200;
}
#endif

static void mod_irq_restore(uint16_t flags)
{
    if (flags & 0x0200) {
        _enable();
    }
}

/*============================================================================
 * INTERNAL CONSTANTS
 *============================================================================*/

#define PAL_CLOCK           3546895UL   /* Amiga PAL clock frequency */
#define DEFAULT_BPM         125         /* Default tempo */
#define DEFAULT_SPEED       6           /* Default speed (ticks/row) */
#define DEFAULT_MIX_FREQ    22050       /* Default mixing frequency */
#define BENCHMARK_SHORT_FRAMES 128      /* Slow-CPU wrap-safe timing window */
#define BENCHMARK_LONG_FRAMES  256      /* Lower-overhead timing window */
#define BENCHMARK_LONG_MAX_TICKS 30000  /* Doubled timing must fit in 16-bit PIT */
#define BENCHMARK_BUDGET_TICKS 596591UL /* 50% of PIT input clock */

/* DMA buffer: enough for 1/50th of a second, double-buffered */
#define DMA_BUFFER_ALIGN    65536UL     /* Must not cross 64KB boundary */

/* MOD file offsets */
#define MOD_HEADER_SIZE     1084        /* Offset to pattern data */
#define MOD_TITLE_OFFSET    0
#define MOD_TITLE_LENGTH    20
#define MOD_INST_OFFSET     20          /* First instrument at byte 20 */
#define MOD_INST_SIZE       30          /* 30 bytes per instrument in file */
#define MOD_SONGLEN_OFFSET  950
#define MOD_RESTART_OFFSET  951
#define MOD_ORDER_OFFSET    952
#define MOD_SIG_OFFSET      1080
#define MOD_FILE_BUFFER_SIZE 8192
#define MOD_PATTERN_BUFFER_SIZE 2048

/* Sound Blaster ports (relative to base) */
#define SB_MIXER_ADDR       0x04
#define SB_MIXER_DATA       0x05
#define SB_DSP_RESET        0x06
#define SB_DSP_READ         0x0A
#define SB_DSP_WRITE        0x0C
#define SB_DSP_STATUS       0x0E        /* Also read to ACK interrupt */
#define SB_DSP_ACK16        0x0F        /* ACK 16-bit interrupt */

/* DMA controller ports (channel 1) */
#define DMA_MASK_REG        0x0A
#define DMA_MODE_REG        0x0B
#define DMA_FLIPFLOP        0x0C
#define DMA_ADDR_CH1        0x02
#define DMA_COUNT_CH1       0x03
#define DMA_PAGE_CH1        0x83

/* PIC */
#define PIC_CMD             0x20
#define PIC_DATA            0x21
#define PIC_EOI             0x20

/*============================================================================
 * VIBRATO/TREMOLO SINE TABLE (64 entries, +-256 range)
 *============================================================================*/

static const int16_t vibrato_table[64] = {
       0,   25,   49,   74,   97,  120,  141,  162,
     181,  197,  213,  226,  236,  244,  251,  254,
     256,  254,  251,  244,  236,  226,  213,  197,
     181,  162,  141,  120,   97,   74,   49,   25,
       0,  -25,  -49,  -74,  -97, -120, -141, -162,
    -181, -197, -213, -226, -236, -244, -251, -254,
    -256, -254, -251, -244, -236, -226, -213, -197,
    -181, -162, -141, -120,  -97,  -74,  -49,  -25
};

/*============================================================================
 * INTERNAL STRUCTURES
 *============================================================================*/

/* Instrument (sample) info — matches SarInst from original */
typedef struct {
    char        name[MOD_INST_NAME_LENGTH]; /* Sample name */
    uint8_t __far *data;        /* Far pointer to sample data in DOS memory */
    uint32_t    gus_address;    /* GF1 DRAM address, or 0xFFFFFFFF if absent */
    uint16_t    length;         /* Sample length in bytes */
    uint8_t     finetune;       /* Finetune value (0-15) */
    uint8_t     volume;         /* Default volume (0-64) */
    uint16_t    loop_start;     /* Loop start offset */
    uint16_t    loop_length;    /* Loop length (>1 = loop enabled) */
    uint8_t     looping;        /* 1 if loop_length > 1 */
} mod_instrument_t;

/* Decoded note from pattern */
typedef struct {
    uint8_t     instrument;     /* Instrument number (0 = no change) */
    uint16_t    period;         /* Amiga period (0 = no note) */
    uint8_t     effect_cmd;     /* Effect command (0x0-0xF) */
    uint8_t     effect_param;   /* Effect parameter */
} mod_note_t;

/* Per-channel playback state — matches SarChannel from original */
typedef struct {
    /* Current playback */
    uint8_t     volume;         /* Current volume (0-64) */
    uint16_t    period;         /* Current period */
    uint16_t    frequency;      /* Calculated frequency */

    /* Sample state */
    uint8_t __far *sample_data; /* Far pointer to current sample */
    uint8_t     instrument;     /* Current instrument number */
    uint16_t    sample_ofs;     /* Integer part of sample position */
    uint8_t     sample_frac;    /* Fractional part (8-bit, 0-255) */
    uint16_t    sample_end;     /* Sample end offset */
    uint16_t    loop_start;     /* Loop start */
    uint16_t    loop_end;       /* Loop end */
    uint8_t     looping;        /* Loop flag */
    uint32_t    freq_adder;     /* Fixed-point frequency step (8.8) */

    /* Effect state */
    uint8_t     effect_cmd;     /* Current effect command */
    uint8_t     effect_param;   /* Current effect parameter */

    /* Tone portamento */
    uint16_t    porta_target;   /* Target period for tone portamento */
    int8_t      porta_speed;    /* Portamento speed (signed) */

    /* Vibrato */
    uint8_t     vib_pos;        /* Position in sine table (0-63) */
    uint16_t    vib_center;     /* Center period */
    uint8_t     vib_speed;      /* Vibrato speed */
    uint8_t     vib_depth;      /* Vibrato depth */
    uint8_t     new_note_vib;   /* Reset vibrato on new note */

    /* Tremolo */
    uint8_t     trem_pos;       /* Tremolo position */
    uint8_t     trem_center;    /* Center volume */
    uint8_t     trem_speed;     /* Tremolo speed */
    uint8_t     trem_depth;     /* Tremolo depth */

    /* Misc */
    uint8_t     retrig_count;   /* Note retrigger counter */
    uint8_t     old_volume;     /* Volume before effects */
    uint8_t     new_note;       /* New note flag */

    /* Stereo panning */
    uint8_t     left_vol;       /* Left channel volume (0 or 255) */
    uint8_t     right_vol;      /* Right channel volume (0 or 255) */

    /* Last state programmed into the GF1 voice */
    uint16_t    gus_period;
    uint8_t     gus_volume;
    uint8_t     gus_synced;
} mod_channel_t;

#ifdef __WATCOMC__
typedef char mod_channel_asm_layout_must_match[
    sizeof(mod_channel_t) == 48 &&
    offsetof(mod_channel_t, period) == 1 &&
    offsetof(mod_channel_t, frequency) == 3 &&
    offsetof(mod_channel_t, sample_ofs) == 10 &&
    offsetof(mod_channel_t, sample_frac) == 12 &&
    offsetof(mod_channel_t, freq_adder) == 20 &&
    offsetof(mod_channel_t, effect_cmd) == 24 &&
    offsetof(mod_channel_t, effect_param) == 25 &&
    offsetof(mod_channel_t, porta_target) == 26 &&
    offsetof(mod_channel_t, porta_speed) == 28 &&
    offsetof(mod_channel_t, vib_pos) == 29 &&
    offsetof(mod_channel_t, vib_center) == 30 &&
    offsetof(mod_channel_t, vib_speed) == 32 &&
    offsetof(mod_channel_t, vib_depth) == 33 &&
    offsetof(mod_channel_t, trem_pos) == 35 &&
    offsetof(mod_channel_t, trem_center) == 36 &&
    offsetof(mod_channel_t, trem_speed) == 37 &&
    offsetof(mod_channel_t, trem_depth) == 38 &&
    offsetof(mod_channel_t, retrig_count) == 39 &&
    offsetof(mod_channel_t, new_note) == 41 ? 1 : -1];
#endif

/* Sound Blaster device info */
typedef struct {
    uint16_t    base;           /* Base I/O port */
    uint8_t     irq;            /* IRQ number */
    uint8_t     dma;            /* DMA channel */
    uint8_t     version_major;  /* DSP version major */
    uint8_t     version_minor;  /* DSP version minor */
    uint16_t    mix_freq;       /* Mixing frequency */
    uint8_t     stereo;         /* Stereo capable and enabled */
} sb_device_t;

/* Complete player state */
typedef struct {
    /* Song data */
    char        name[MOD_NAME_LENGTH + 1];
    uint8_t     num_channels;
    uint8_t     num_patterns;
    uint8_t     song_length;
    uint8_t     restart_pos;
    uint8_t     order[MOD_MAX_ORDERS];

    /* Pattern data: array of far pointers to pattern data */
    uint8_t __far *patterns[MOD_MAX_PATTERNS];

    /* Playback state */
    volatile uint8_t  seq_pos;      /* Current position in order table */
    volatile uint8_t  pat_row;      /* Current row (0-63) */
    uint16_t    pat_offset;         /* Byte offset within current pattern */
    uint8_t     row_size;           /* Bytes per row (num_channels * 5) */

    uint8_t     speed;              /* Ticks per row (default 6) */
    uint8_t     bpm;                /* Beats per minute (default 125) */
    volatile uint8_t tick_count;    /* Tick countdown */
    uint8_t     delay;              /* Pattern delay counter */

    /* Tempo-accurate sample counting (decouples ISR rate from BPM) */
    uint16_t    samples_per_tick;   /* mix_freq * 5 / (2 * bpm) */
    uint16_t    tick_samples_left;  /* Samples remaining in current tick */

    /* Instruments */
    mod_instrument_t instruments[MOD_MAX_INSTRUMENTS];

    /* Channels */
    mod_channel_t channels[MOD_MAX_CHANNELS];

    /* Configuration */
    uint8_t     master_volume;
    uint8_t     interpolation;

    /* Status */
    volatile uint8_t playing;       /* 1 = playing, 0 = stopped */
    uint8_t     loaded;             /* 1 = song loaded */
} mod_song_t;

/*============================================================================
 * DMA BUFFER STATE
 *============================================================================*/

typedef struct {
    uint8_t __far *buffer;          /* DMA buffer (far pointer) */
    uint32_t    phys_addr;          /* Physical address for DMA */
    uint16_t    half_size;          /* Size of each half in bytes */
    uint16_t    total_size;         /* Total buffer size */
    uint8_t     current_half;       /* Half expected to complete next */
    uint16_t    segment;            /* DOS memory segment */
} dma_buffer_t;

/*============================================================================
 * GLOBALS
 *============================================================================*/

static mod_song_t       g_song;
static sb_device_t      g_sb;
static retro_gus_voice_update_t g_gus_updates[MOD_MAX_CHANNELS];
static retro_gus_voice_start_t g_gus_starts[MOD_MAX_CHANNELS];
static dma_buffer_t     g_dma;
static char             g_mod_file_buffer[MOD_FILE_BUFFER_SIZE];
static uint8_t          g_mod_pattern_buffer[MOD_PATTERN_BUFFER_SIZE];
static mod_backend_t    g_backend = MOD_BACKEND_AUTO;
static uint8_t          g_gus_bpm;

#define MOD_REFILL_NONE 0xFF

static volatile uint8_t  g_refill_half = MOD_REFILL_NONE;
static volatile uint8_t  g_mixing_half = MOD_REFILL_NONE;
static volatile uint16_t g_refill_overruns = 0;

/*============================================================================
 * VOLUME LOOKUP TABLE
 *
 * Pre-computed table: 65 volume levels x 256 sample byte values = 16,640 bytes.
 * Eliminates ALL multiplies from the inner mixing loop.
 *
 * Access: g_vol_table[volume * 256 + (uint8_t)sample_byte] = scaled_sample
 * Built once at init, used during foreground DMA refills.
 *============================================================================*/

/* Full table on far heap: 65 rows x 256 columns = 16,640 bytes */
static int8_t __far *g_vol_table = 0;

/* Near 256-byte table in DGROUP for current channel (fast ASM access via SS:) */
static int8_t g_near_vol[256];
static uint8_t g_near_vol_cached = 0xFF; /* Track last loaded row; skip copy if unchanged */

/*
 * Total mix channels: MOD instrument channels + SFX effect channels.
 * The ASM mixer just sees N channels in the state array — it doesn't
 * care whether they're driven by MOD patterns or SFX triggers.
 */
#define MOD_TOTAL_CHANNELS  (MOD_MAX_CHANNELS + MOD_SFX_CHANNELS)

/*
 * Per-channel near volume tables (12 x 256 = 3072 bytes DGROUP).
 * Eliminates the 256-byte _fmemcpy between channels during each refill.
 * Each channel keeps its own cached vol row; only re-copied when
 * that channel's combined volume actually changes.
 */
static int8_t g_near_vol_ch[MOD_TOTAL_CHANNELS][256];
static uint8_t g_near_vol_cached_ch[MOD_TOTAL_CHANNELS];

/*
 * Packed channel state for mod_mix_all_asm.  20 bytes per channel,
 * filled by C code before the single ASM call.  Static to avoid
 * 160 bytes of foreground stack pressure.
 */
typedef struct {
    uint16_t    smp_off;        /* +0:  far ptr offset  */
    uint16_t    smp_seg;        /* +2:  far ptr segment */
    uint16_t    smp_ofs;        /* +4:  sample position */
    uint8_t     smp_frac;       /* +6:  fractional pos  */
    uint8_t     add_frac;       /* +7:  frac increment  */
    uint16_t    add_int;        /* +8:  int  increment  */
    uint16_t    vol_near;       /* +10: near vol table  */
    uint16_t    smp_end;        /* +12: sample end      */
    uint16_t    loop_start;     /* +14: 0xFFFF = no loop */
    uint16_t    loop_end;       /* +16: 0xFFFF = no loop */
    uint8_t     active;         /* +18: 1 = mix, 0 = skip */
    uint8_t     pad;            /* +19: alignment        */
} mod_mix_state_t;               /* 20 bytes total */

static mod_mix_state_t g_mix_states[MOD_TOTAL_CHANNELS];
static uint16_t g_stereo_start_ofs[MOD_TOTAL_CHANNELS];
static uint8_t  g_stereo_start_frac[MOD_TOTAL_CHANNELS];
static uint16_t g_stereo_left_ofs[MOD_TOTAL_CHANNELS];
static uint8_t  g_stereo_left_frac[MOD_TOTAL_CHANNELS];

/*============================================================================
 * SFX (SOUND EFFECTS) INTERNAL STATE
 *============================================================================*/

/* Registered SFX definitions (set by the game, read during refill) */
static mod_sfx_def_t g_sfx_defs[MOD_MAX_SFX];
static uint8_t       g_sfx_registered[MOD_MAX_SFX]; /* 1 = slot has valid def */

/* Per-SFX-channel playback state */
typedef struct {
    uint8_t     active;         /* 1 = playing, 0 = idle */
    uint8_t     sfx_id;         /* Which registered SFX */
    uint8_t     priority;       /* For channel stealing */
    uint8_t     volume;         /* Current volume (0-64) */
    uint8_t     pan;            /* 0=left, 128=center, 255=right */
    uint8_t     pad;
    uint16_t    sample_ofs;     /* Current sample position */
    uint8_t     sample_frac;    /* Fractional sample position */
    uint8_t     pad2;
    uint32_t    freq_adder;     /* Fixed-point 8.8 frequency step */
    const uint8_t __far *sample_data; /* Pointer to sample data */
    uint16_t    sample_end;     /* Sample end offset */
    uint16_t    loop_start;     /* 0xFFFF = no loop */
    uint16_t    loop_end;       /* 0xFFFF = no loop */
} mod_sfx_ch_t;

static mod_sfx_ch_t g_sfx_ch[MOD_SFX_CHANNELS];

/*============================================================================
 * PROCEDURAL SFX INTERNAL STATE
 *============================================================================*/

/* Registered synth definitions (up to MOD_MAX_SYNTH_SFX) */
static mod_sfx_synth_def_t g_sfx_synth[MOD_MAX_SYNTH_SFX];
static uint8_t g_sfx_synth_used[MOD_MAX_SYNTH_SFX];

/* Maps sfx_id -> synth slot index (0xFF = not a synth SFX) */
static uint8_t g_sfx_to_synth[MOD_MAX_SFX];

/* Per-channel synth playback state */
static uint8_t g_sfx_ch_synth_state[MOD_SFX_CHANNELS][SFX_SYNTH_STATE_SIZE];
static uint8_t g_sfx_ch_is_synth[MOD_SFX_CHANNELS];
static uint8_t g_sfx_ch_synth_slot[MOD_SFX_CHANNELS];
static uint8_t g_sfx_ch_synth_done[MOD_SFX_CHANNELS];

/* Per-channel synthesis buffers (far memory, not DGROUP) */
static int8_t __far g_sfx_synth_buf[MOD_SFX_CHANNELS][512];

/*
 * 16-bit intermediate mix buffer (DGROUP near, 2KB).
 * Channels are accumulated here in signed 16-bit, then a final pass
 * divides by channel count and converts to 8-bit unsigned for DMA.
 */
static int16_t g_mix_buf16[1024];
static int16_t g_mix_buf16_r[1024]; /* Right channel (stereo two-pass) */

#ifdef __WATCOMC__
extern void mod_process_effects_asm(
    void __near *channels,
    uint16_t num_channels,
    uint16_t mix_freq,
    uint16_t sb_backend);
#pragma aux mod_process_effects_asm parm caller [] \
    modify [ax bx cx dx si di es ds]

extern void mod_convert_pattern_asm(
    const uint8_t __far *source,
    uint8_t __far *destination,
    uint16_t note_count);
#pragma aux mod_convert_pattern_asm parm caller [] \
    modify [ax bx cx dx si di es ds]

/*
 * ASM mixer function — mixes one channel using volume table lookup.
 * Returns uint32_t: DX = new smp_ofs, AX = new smp_frac.
 */
extern uint32_t mod_mix_channel_asm(
    uint8_t __far *buffer,
    uint16_t       length,
    uint8_t __far *sample_data,
    uint16_t       smp_ofs,
    uint16_t       smp_frac,
    uint16_t       add_int,
    uint16_t       add_frac,
    uint16_t       vol_near_ofs,
    uint16_t       sample_end,
    uint16_t       loop_start,
    uint16_t       loop_end
);
#pragma aux mod_mix_channel_asm parm caller [] modify [ax bx cx dx si di es ds]

/*
 * Write-only ASM mixer — first active channel writes directly to buffer,
 * replacing both the buffer clear and first-channel mix (no add, no saturation).
 * Same parameters and return as mod_mix_channel_asm.
 */
extern uint32_t mod_mix_channel_write_asm(
    uint8_t __far *buffer,
    uint16_t       length,
    uint8_t __far *sample_data,
    uint16_t       smp_ofs,
    uint16_t       smp_frac,
    uint16_t       add_int,
    uint16_t       add_frac,
    uint16_t       vol_near_ofs,
    uint16_t       sample_end,
    uint16_t       loop_start,
    uint16_t       loop_end
);
#pragma aux mod_mix_channel_write_asm parm caller [] modify [ax bx cx dx si di es ds]

/*
 * All-in-one 16-bit accumulator mixer.
 * Phase 1: mix all channels into 16-bit near buffer (no saturation).
 * Phase 2: clip to [-128,+127], convert to unsigned, write to far DMA.
 *          Matches ProTracker/FT2 behavior (no divide-by-N).
 */
extern void mod_mix_all_asm(
    uint8_t __far *dma_buffer,
    uint16_t       length,
    void __near   *states,      /* mod_mix_state_t array */
    uint16_t       num_channels,
    int16_t __near *mix_buf16,  /* 16-bit intermediate buffer */
    uint16_t       interp       /* 1 = linear interpolation, 0 = nearest */
);
#pragma aux mod_mix_all_asm parm caller [] modify [ax bx cx dx si di es ds]

/*
 * Stereo interleaved conversion: two 16-bit near buffers → interleaved
 * 8-bit unsigned stereo output.  ×4 unrolled, ~35 cyc/pair on 286.
 */
extern void mod_stereo_convert_asm(
    uint8_t __far  *dma_buffer,
    uint16_t        length,
    int16_t __near *mix_buf_L,
    int16_t __near *mix_buf_R
);
#pragma aux mod_stereo_convert_asm parm caller [] modify [ax bx cx dx si di es ds]
#endif /* __WATCOMC__ */

/* Build the full 65x256 volume table at init time (called once) */
static int vol_table_init(void)
{
    int v, s;

#ifdef __WATCOMC__
    g_vol_table = (int8_t __far *)_fmalloc(65UL * 256);
#else
    g_vol_table = (int8_t *)malloc(65 * 256);
#endif
    if (!g_vol_table) return 0;

    g_near_vol_cached = 0xFF;  /* Invalidate row cache */
    memset(g_near_vol_cached_ch, 0xFF, sizeof(g_near_vol_cached_ch));

    for (v = 0; v <= 64; v++) {
        int8_t __far *row = g_vol_table + (uint16_t)v * 256;
        for (s = 0; s < 256; s++) {
            /* s as unsigned 0-255, reinterpret as signed sample byte */
            row[s] = (int8_t)(((int16_t)(int8_t)s * v) >> 6);
        }
    }
    return 1;
}

/* Free the volume table */
static void vol_table_free(void)
{
    if (g_vol_table) {
#ifdef __WATCOMC__
        _ffree(g_vol_table);
#else
        free(g_vol_table);
#endif
        g_vol_table = 0;
    }
    g_near_vol_cached = 0xFF;  /* Invalidate row cache */
    memset(g_near_vol_cached_ch, 0xFF, sizeof(g_near_vol_cached_ch));
}

/* Copy one volume row from far table to near DGROUP array */
static void vol_table_load_row(uint8_t combined_vol)
{
    int8_t __far *row;

    if (combined_vol > 64) combined_vol = 64;
    if (combined_vol == g_near_vol_cached) return;  /* Already loaded */
    g_near_vol_cached = combined_vol;
    row = g_vol_table + (uint16_t)combined_vol * 256;

#ifdef __WATCOMC__
    _fmemcpy(g_near_vol, row, 256);
#else
    memcpy(g_near_vol, row, 256);
#endif
}

/* Old ISR vector to restore on shutdown */
static void (__interrupt __far *g_old_irq_handler)(void) = 0;
static uint8_t g_old_pic_mask  = 0;
static uint8_t g_irq_installed = 0;

/*============================================================================
 * CPU SPEED BENCHMARK
 *
 * Times the ASM mixer using PIT channel 0 (1.193182 MHz) to determine
 * the maximum safe mixing frequency for this CPU.
 * Called once during retro_mod_init() when mix_freq == 0.
 *============================================================================*/

#ifdef __WATCOMC__
static void benchmark_mix_path(
    uint8_t __far *dummy_buf,
    uint16_t interp,
    uint16_t frames)
{
    uint16_t total_ch = 4 + MOD_SFX_CHANNELS;
    int i;

    for (i = 4; i < total_ch; i++) {
        g_mix_states[i].active = 0;
    }

    if (g_sb.stereo) {
        memset(g_mix_buf16, 0, frames * sizeof(int16_t));
        memset(g_mix_buf16_r, 0, frames * sizeof(int16_t));

        for (i = 0; i < 4; i++) {
            g_mix_states[i].smp_ofs = 0;
            g_mix_states[i].smp_frac = 0;
            g_mix_states[i].active = (i == 0 || i == 3);
        }
        mod_mix_all_asm((uint8_t __far *)0L, frames,
                        (void __near *)g_mix_states, total_ch,
                        (int16_t __near *)g_mix_buf16, interp);

        for (i = 0; i < 4; i++) {
            g_mix_states[i].smp_ofs = 0;
            g_mix_states[i].smp_frac = 0;
            g_mix_states[i].active = (i == 1 || i == 2);
        }
        mod_mix_all_asm((uint8_t __far *)0L, frames,
                        (void __near *)g_mix_states, total_ch,
                        (int16_t __near *)g_mix_buf16_r, interp);
        mod_stereo_convert_asm(dummy_buf, frames,
                               (int16_t __near *)g_mix_buf16,
                               (int16_t __near *)g_mix_buf16_r);
    } else {
        for (i = 0; i < 4; i++) {
            g_mix_states[i].smp_ofs = 0;
            g_mix_states[i].smp_frac = 0;
            g_mix_states[i].active = 1;
        }
        mod_mix_all_asm(dummy_buf, frames,
                        (void __near *)g_mix_states, total_ch,
                        (int16_t __near *)g_mix_buf16, interp);
    }
}

static uint16_t benchmark_mixer(void)
{
    uint8_t __far *dummy_smp = (uint8_t __far *)g_sfx_synth_buf[0];
    uint8_t __far *dummy_buf = (uint8_t __far *)g_sfx_synth_buf[1];
    uint16_t pit_start, pit_end;
    uint16_t elapsed_nearest, elapsed_interp;
    uint16_t benchmark_frames;
    uint32_t max_nearest, max_interp;
    uint8_t benchmark_interp;
    int i;

    /* Sawtooth test data exercises all byte values */
    for (i = 0; i < 512; i++) dummy_smp[i] = (uint8_t)i;

    /*
     * Set up 4 active channels using the REAL mod_mix_all_asm path.
     * The old benchmark used the per-channel functions which are far
     * slower (no SMC, no ×4 unroll, far pointer overhead per sample)
     * and severely underestimated the CPU's actual mixing capability.
     */
    vol_table_load_row(48);  /* Typical gameplay volume */
    for (i = 0; i < 4; i++) {
        mod_mix_state_t *s = &g_mix_states[i];
        _fmemcpy(g_near_vol_ch[i],
                 g_vol_table + (uint16_t)48 * 256, 256);
        s->smp_off    = FP_OFF((uint8_t __far *)dummy_smp);
        s->smp_seg    = FP_SEG((uint8_t __far *)dummy_smp);
        s->smp_ofs    = 0;
        s->smp_frac   = 0;
        s->add_int    = 1;
        s->add_frac   = 128;
        s->vol_near   = (uint16_t)(void __near *)g_near_vol_ch[i];
        s->smp_end    = 512;
        s->loop_start = 0;
        s->loop_end   = 512;
        s->active     = 1;
        s->pad        = 0;
    }

    _disable();

    /*
     * Reprogram PIT channel 0 to Mode 2 (rate generator), count=65536.
     * Mode 2 counts DOWN BY 1, giving the full 65536-tick range = ~54.9 ms.
     */
    outp(0x43, 0x34);      /* Counter 0, lo/hi byte, Mode 2, binary */
    outp(0x40, 0x00);      /* Low byte  = 0 (count = 65536) */
    outp(0x40, 0x00);      /* High byte = 0 */

    /* IO delay — let the PIT load the new count */
    { volatile uint8_t d; d = inp(0x61); d = inp(0x61); d = inp(0x61); (void)d; }

    /* Time the nearest-neighbor path. */
    outp(0x43, 0x00);
    pit_start  = inp(0x40);
    pit_start |= (uint16_t)inp(0x40) << 8;
    benchmark_mix_path(dummy_buf, 0, BENCHMARK_SHORT_FRAMES);
    outp(0x43, 0x00);
    pit_end  = inp(0x40);
    pit_end |= (uint16_t)inp(0x40) << 8;
    elapsed_nearest = pit_start - pit_end;
    if (elapsed_nearest < 10) elapsed_nearest = 10;
    benchmark_frames = BENCHMARK_SHORT_FRAMES;

    if (elapsed_nearest <= BENCHMARK_LONG_MAX_TICKS) {
        outp(0x43, 0x00);
        pit_start  = inp(0x40);
        pit_start |= (uint16_t)inp(0x40) << 8;
        benchmark_mix_path(dummy_buf, 0, BENCHMARK_LONG_FRAMES);
        outp(0x43, 0x00);
        pit_end  = inp(0x40);
        pit_end |= (uint16_t)inp(0x40) << 8;
        elapsed_nearest = pit_start - pit_end;
        if (elapsed_nearest < 10) elapsed_nearest = 10;
        benchmark_frames = BENCHMARK_LONG_FRAMES;
    }

    max_nearest = ((uint32_t)benchmark_frames * BENCHMARK_BUDGET_TICKS) /
                  (uint32_t)elapsed_nearest;

    /*
     * Rates below 16 kHz never interpolate. Skip that benchmark when the
     * nearest path already rules out 16 kHz; on very slow CPUs the slower
     * path can exceed the PIT's 54.9 ms range and appear fast after wrapping.
     */
    benchmark_interp = g_song.interpolation && max_nearest >= 16000;
    elapsed_interp = 0;
    if (benchmark_interp) {
        outp(0x43, 0x00);
        pit_start  = inp(0x40);
        pit_start |= (uint16_t)inp(0x40) << 8;
        benchmark_mix_path(dummy_buf, 1, benchmark_frames);
        outp(0x43, 0x00);
        pit_end  = inp(0x40);
        pit_end |= (uint16_t)inp(0x40) << 8;
        elapsed_interp = pit_start - pit_end;
        if (elapsed_interp < 10) elapsed_interp = 10;
    }

    /* Restore PIT to BIOS default: Mode 3 (square wave), count=65536 */
    outp(0x43, 0x36);      /* Counter 0, lo/hi byte, Mode 3, binary */
    outp(0x40, 0x00);
    outp(0x40, 0x00);

    _enable();

    /*
         * Each timing mixes benchmark_frames sample frames through the selected
         * output path. At rate F, CPU usage is:
         * F * elapsed / benchmark_frames PIT ticks/sec.
     *
            * Budget = 50% of PIT clock = 0.50 * 1,193,182 = 596,591 PIT/sec.
     *
            *   F * elapsed / benchmark_frames <= 596,591
     *
    * The foreground mixer must finish within one 20 ms DMA-half period.
        * A 50% budget leaves half the CPU for gameplay, rendering, and IRQs.
     */
        max_interp = benchmark_interp
                        ? ((uint32_t)benchmark_frames * BENCHMARK_BUDGET_TICKS) /
                            (uint32_t)elapsed_interp
            : 0;

        printf("Benchmark: %s nearest=%u (%lu Hz)",
            g_sb.stereo ? "stereo" : "mono", elapsed_nearest, max_nearest);
        if (benchmark_interp) {
         printf(" interp=%u (%lu Hz)", elapsed_interp, max_interp);
        } else if (g_song.interpolation) {
         printf(" interp=skipped");
        }
        printf("\n");

        if (max_interp >= 44100) { printf("Selected: BEST (44100)\n"); return MOD_QUALITY_BEST; }
        if (max_interp >= 22050) { printf("Selected: HIGH (22050)\n"); return MOD_QUALITY_HIGH; }
        if (max_interp >= 16000) { printf("Selected: MEDIUM (16000)\n"); return MOD_QUALITY_MEDIUM; }
        if (max_nearest >= 11025) { printf("Selected: LOW (11025)\n"); return MOD_QUALITY_LOW; }
        if (max_nearest >= 8000)  { printf("Selected: LOWEST (8000)\n"); return MOD_QUALITY_LOWEST; }
    printf("Selected: XT (5512)\n");
    return MOD_QUALITY_XT;
}
#endif /* __WATCOMC__ */

/*============================================================================
 * FORWARD DECLARATIONS
 *============================================================================*/

static void mod_fill_half(uint8_t half);
static void mod_publish_refill(void);
static void mod_get_next_note(void);
static void mod_process_commands(void);
static void mod_process_continuous_commands(void);
static void mod_fill_buffer(uint8_t __far *buffer, uint16_t length);
static void mod_fill_buffer_stereo(uint8_t __far *buffer, uint16_t length);

/* Sound Blaster helpers */
static int      sb_reset(uint16_t base);
static void     sb_write_dsp(uint8_t val);
static uint8_t  sb_read_dsp(void);
static void     sb_get_version(void);
static void     sb_ack_irq(void);
static int      sb_alloc_dma(void);
static void     sb_free_dma(void);
static void     sb_program_dma(void);
static void     sb_start_dma(void);
static void     sb_stop_dma(void);
static void     sb_hook_irq(void);
static void     sb_unhook_irq(void);

static void mod_publish_refill(void)
{
    uint8_t half = g_dma.current_half;
    uint8_t next_playing_half = half ^ 1;

    if (g_refill_half != MOD_REFILL_NONE ||
        g_mixing_half == next_playing_half) {
        g_refill_overruns++;
    }

    /* Only the most recently completed half is safe to write. */
    g_refill_half = half;
    g_dma.current_half = next_playing_half;
}

/*============================================================================
 * SOUND BLASTER LOW-LEVEL DRIVER
 *============================================================================*/

#ifdef __WATCOMC__

/* Write a byte to the SB DSP */
static void sb_write_dsp(uint8_t val)
{
    uint16_t port = g_sb.base + SB_DSP_WRITE;
    /* Wait until DSP is ready (bit 7 clear) */
    while (inp(port) & 0x80)
        ;
    outp(port, val);
}

/* Read a byte from the SB DSP */
static uint8_t sb_read_dsp(void)
{
    uint16_t port_status = g_sb.base + SB_DSP_STATUS;
    uint16_t port_read   = g_sb.base + SB_DSP_READ;
    /* Wait until data available (bit 7 set) */
    while (!(inp(port_status) & 0x80))
        ;
    return inp(port_read);
}

/* Reset/detect SB at a specific base address */
static int sb_reset(uint16_t base)
{
    uint16_t reset_port = base + SB_DSP_RESET;
    uint16_t status_port = base + SB_DSP_STATUS;
    uint16_t read_port = base + SB_DSP_READ;
    int i;

    /* Reset sequence: write 1, wait, write 0, wait for 0xAA */
    outp(reset_port, 1);
    /* Delay ~3 microseconds (read port several times) */
    for (i = 0; i < 100; i++) {
        inp(reset_port);
    }
    outp(reset_port, 0);

    /* Wait for DSP ready (up to ~100ms) */
    for (i = 0; i < 1000; i++) {
        if (inp(status_port) & 0x80) {
            if (inp(read_port) == 0xAA) {
                return 1; /* Success */
            }
        }
    }
    return 0; /* Not found */
}

/* Get SB DSP version */
static void sb_get_version(void)
{
    sb_write_dsp(0xE1);
    g_sb.version_major = sb_read_dsp();
    g_sb.version_minor = sb_read_dsp();
}

/* Acknowledge SB interrupt */
static void sb_ack_irq(void)
{
    /* Read DSP status port to acknowledge */
    inp(g_sb.base + SB_DSP_STATUS);
}

/* Write to SB mixer register */
static void sb_write_mixer(uint8_t reg, uint8_t val)
{
    outp(g_sb.base + SB_MIXER_ADDR, reg);
    outp(g_sb.base + SB_MIXER_DATA, val);
}

/*
 * Allocate DMA buffer that doesn't cross a 64KB physical boundary.
 * We allocate twice the needed size and pick the aligned portion.
 */
static int sb_alloc_dma(void)
{
    uint16_t buf_size;
    uint32_t phys;
    uint16_t seg;

    /* Buffer size: samples per tick period, doubled for ping-pong */
    buf_size = g_sb.mix_freq / 50;
    if (g_sb.stereo) buf_size *= 2;
    buf_size *= 2;  /* Double buffer */

    /* Round up to even */
    buf_size = (buf_size + 1) & ~1;

    g_dma.half_size  = buf_size / 2;
    g_dma.total_size = buf_size;

    /*
     * Allocate from DOS. We need the buffer to not cross a 64K boundary.
     * Strategy: allocate double size, find aligned region.
     */
    {
        uint16_t alloc_paras = (uint32_t)(buf_size * 2 + 15) / 16;
        union REGS regs;
        struct SREGS sregs;

        regs.h.ah = 0x48;  /* DOS allocate memory */
        regs.w.bx = alloc_paras;
        intdosx(&regs, &regs, &sregs);

        if (regs.w.cflag) {
            return 0; /* Allocation failed */
        }

        seg = regs.w.ax;
        phys = (uint32_t)seg << 4;

        /* Check if it crosses a 64K boundary */
        if ((phys & 0xFFFF0000UL) != ((phys + buf_size - 1) & 0xFFFF0000UL)) {
            /* Advance to next 64K boundary */
            phys = (phys + 0x10000UL) & 0xFFFF0000UL;
        }

        g_dma.phys_addr = phys;
        g_dma.segment   = seg;

        /* Create far pointer to the aligned region */
        {
            uint16_t buf_seg = (uint16_t)(phys >> 4);
            uint16_t buf_ofs = (uint16_t)(phys & 0x0F);
            g_dma.buffer = (uint8_t __far *)MK_FP(buf_seg, buf_ofs);
        }
    }

    /* Clear the buffer */
    {
        uint16_t i;
        for (i = 0; i < g_dma.total_size; i++) {
            g_dma.buffer[i] = 0x80; /* Unsigned silence */
        }
    }

    g_dma.current_half = 0;

    return 1;
}

/* Free DMA buffer */
static void sb_free_dma(void)
{
    if (g_dma.segment) {
        union REGS regs;

        regs.h.ah = 0x49;  /* DOS free memory */
        /* ES = segment to free */
        {
            struct SREGS sregs;
            segread(&sregs);
            sregs.es = g_dma.segment;
            intdosx(&regs, &regs, &sregs);
        }
        g_dma.segment = 0;
        g_dma.buffer = 0;
    }
}

/* Program the DMA controller for auto-init transfer */
static void sb_program_dma(void)
{
    uint32_t addr = g_dma.phys_addr;
    uint16_t count = g_dma.total_size - 1;

    _disable();

    /* Mask DMA channel 1 */
    outp(DMA_MASK_REG, 0x05);  /* Channel 1 + mask bit */

    /* Clear byte flip-flop */
    outp(DMA_FLIPFLOP, 0x00);

    /* Set mode: single mode, auto-init, read (DAC playback) */
    outp(DMA_MODE_REG, 0x59);  /* Channel 1, auto-init, read, single */

    /* Set base address (low byte, high byte) */
    outp(DMA_ADDR_CH1, (uint8_t)(addr & 0xFF));
    outp(DMA_ADDR_CH1, (uint8_t)((addr >> 8) & 0xFF));

    /* Set page register */
    outp(DMA_PAGE_CH1, (uint8_t)((addr >> 16) & 0xFF));

    /* Set transfer count (low byte, high byte) */
    outp(DMA_COUNT_CH1, (uint8_t)(count & 0xFF));
    outp(DMA_COUNT_CH1, (uint8_t)((count >> 8) & 0xFF));

    /* Unmask DMA channel 1 */
    outp(DMA_MASK_REG, 0x01);

    _enable();
}

/* Start SB DMA playback (auto-init 8-bit) */
static void sb_start_dma(void)
{
    uint16_t buf_half = g_dma.half_size - 1;

    if (g_sb.version_major >= 4) {
        /*
         * SB16 (DSP 4.x): Use native commands for exact sample rate
         * and proper stereo support.
         */

        /* 0x41: Set output sample rate (exact, no time constant rounding) */
        sb_write_dsp(0x41);
        sb_write_dsp((uint8_t)((g_sb.mix_freq >> 8) & 0xFF));  /* High byte */
        sb_write_dsp((uint8_t)(g_sb.mix_freq & 0xFF));          /* Low byte */

        /* 0xC6: 8-bit auto-init DMA, stereo/mono selected by mode byte */
        /* Mode: bit 5 = stereo, bit 4 = signed (0 = unsigned) */
        sb_write_dsp(0xC6);                                     /* 8-bit auto-init */
        sb_write_dsp(g_sb.stereo ? 0x20 : 0x00);               /* mode: stereo or mono, unsigned */
        sb_write_dsp((uint8_t)(buf_half & 0xFF));               /* Count low */
        sb_write_dsp((uint8_t)((buf_half >> 8) & 0xFF));        /* Count high */

    } else {
        /*
         * SB 1.x / 2.0 / Pro (DSP < 4): Legacy time constant + DMA commands.
         */

        /* Set SB time constant */
        {
            uint32_t tc;
            sb_write_dsp(0x40);
            if (g_sb.stereo) {
                /* SB Pro stereo: DSP alternates L/R, need double byte rate */
                tc = 256 - (1000000UL / ((uint32_t)g_sb.mix_freq * 2));
            } else {
                tc = 256 - (1000000UL / (uint32_t)g_sb.mix_freq);
            }
            sb_write_dsp((uint8_t)tc);
        }

        if (g_sb.version_major >= 2) {
            /* Set block size for auto-init */
            sb_write_dsp(0x48);
            sb_write_dsp((uint8_t)(buf_half & 0xFF));
            sb_write_dsp((uint8_t)((buf_half >> 8) & 0xFF));

            if (g_sb.version_major >= 3 && g_sb.stereo) {
                /* SB Pro: high-speed auto-init for stereo */
                sb_write_dsp(0x90);
            } else {
                /* SB 2.0: normal auto-init 8-bit */
                sb_write_dsp(0x1C);
            }
        } else {
            /* SB 1.x: single-cycle DMA (no auto-init) */
            sb_write_dsp(0x14);
            sb_write_dsp((uint8_t)(buf_half & 0xFF));
            sb_write_dsp((uint8_t)((buf_half >> 8) & 0xFF));
        }
    }
}

/* Stop SB DMA */
static void sb_stop_dma(void)
{
    if (g_sb.version_major >= 3 && g_sb.version_major < 4 && g_sb.stereo) {
        /* SB Pro high-speed mode does not accept DSP commands until reset. */
        sb_reset(g_sb.base);
        return;
    }

    if (g_sb.version_major >= 2) {
        sb_write_dsp(0xDA);  /* Exit auto-init DMA */
    }
    sb_write_dsp(0xD0);  /* Halt DMA */
}

/* SB Interrupt Service Routine */
static void __interrupt __far sb_isr(void)
{
    /* Acknowledge SB interrupt */
    sb_ack_irq();

    /* Publish work for the foreground mixer. */
    mod_publish_refill();

    /* SB 1.x: restart single-cycle DMA for next half */
    if (g_sb.version_major < 2) {
        uint16_t buf_half = g_dma.half_size - 1;
        sb_write_dsp(0x14);
        sb_write_dsp((uint8_t)(buf_half & 0xFF));
        sb_write_dsp((uint8_t)((buf_half >> 8) & 0xFF));
    }

    /* Send EOI after all interrupt-owned hardware work is complete. */
    outp(PIC_CMD, PIC_EOI);
}

/* Hook SB IRQ */
static void sb_hook_irq(void)
{
    uint8_t int_num = 0x08 + g_sb.irq;
    uint8_t irq_bit;

    /* Save old handler */
    g_old_irq_handler = _dos_getvect(int_num);

    /* Install our handler */
    _dos_setvect(int_num, sb_isr);

    /* Enable IRQ in PIC */
    irq_bit = (uint8_t)(1 << g_sb.irq);
    g_old_pic_mask = inp(PIC_DATA);
    outp(PIC_DATA, g_old_pic_mask & ~irq_bit);

    g_irq_installed = 1;
}

/* Unhook SB IRQ */
static void sb_unhook_irq(void)
{
    if (g_irq_installed) {
        uint8_t int_num = 0x08 + g_sb.irq;

        _disable();

        /* Restore old handler */
        _dos_setvect(int_num, g_old_irq_handler);

        /* Restore PIC mask */
        outp(PIC_DATA, g_old_pic_mask);

        _enable();

        g_irq_installed = 0;
    }
}

#else /* !__WATCOMC__ — stubs for host compilation */

static int  sb_reset(uint16_t base) { (void)base; return 0; }
static void sb_write_dsp(uint8_t val) { (void)val; }
static uint8_t sb_read_dsp(void) { return 0; }
static void sb_get_version(void) {}
static void sb_ack_irq(void) {}
static void sb_write_mixer(uint8_t r, uint8_t v) { (void)r; (void)v; }
static int  sb_alloc_dma(void) { return 1; }
static void sb_free_dma(void) {}
static void sb_program_dma(void) {}
static void sb_start_dma(void) {}
static void sb_stop_dma(void) {}
static void sb_hook_irq(void) {}
static void sb_unhook_irq(void) {}

#endif /* __WATCOMC__ */

/*============================================================================
 * MOD FILE LOADER
 *============================================================================*/

/* Swap bytes of a big-endian 16-bit word (MOD format is big-endian) */
static uint16_t swap16(uint16_t val)
{
    return (val >> 8) | (val << 8);
}

/* Detect MOD format from signature at offset 1080 */
static int mod_detect_format(const uint8_t *sig, uint8_t *out_channels)
{
    /* 4-channel signatures */
    if (sig[0] == 'M' && sig[1] == '.' && sig[2] == 'K' && sig[3] == '.') {
        *out_channels = 4; return 1;
    }
    if (sig[0] == 'F' && sig[1] == 'L' && sig[2] == 'T' && sig[3] == '4') {
        *out_channels = 4; return 1;
    }
    if (sig[0] == '4' && sig[1] == 'C' && sig[2] == 'H' && sig[3] == 'N') {
        *out_channels = 4; return 1;
    }

    /* 6-channel */
    if (sig[0] == '6' && sig[1] == 'C' && sig[2] == 'H' && sig[3] == 'N') {
        *out_channels = 6; return 1;
    }
    if (sig[0] == 'F' && sig[1] == 'L' && sig[2] == 'T' && sig[3] == '6') {
        *out_channels = 6; return 1;
    }

    /* 8-channel */
    if (sig[0] == '8' && sig[1] == 'C' && sig[2] == 'H' && sig[3] == 'N') {
        *out_channels = 8; return 1;
    }
    if (sig[0] == 'F' && sig[1] == 'L' && sig[2] == 'T' && sig[3] == '8') {
        *out_channels = 8; return 1;
    }

    return 0; /* Unknown format */
}

static int mod_upload_gus_instruments(void)
{
    retro_gus_dram_allocator_t allocator;
    uint32_t address;
    int i;

    retro_gus_dram_allocator_init(&allocator, retro_gus_get_dram_size());
    for (i = 0; i < MOD_MAX_INSTRUMENTS; i++) {
        mod_instrument_t *inst = &g_song.instruments[i];
        uint8_t guard = 0;

        inst->gus_address = 0xFFFFFFFFUL;
        if (!inst->data || inst->length == 0) {
            continue;
        }

        if (!retro_gus_dram_alloc(&allocator,
                                  (uint32_t)inst->length + 1UL,
                                  &address)) {
            return 0;
        }
        if (retro_gus_upload(address, inst->data, inst->length) !=
            RETRO_GUS_OK) {
            return 0;
        }

        if (inst->looping && inst->loop_start < inst->length) {
            guard = inst->data[inst->loop_start];
        }
        if (retro_gus_upload(address + inst->length, &guard, 1) !=
            RETRO_GUS_OK) {
            return 0;
        }
        inst->gus_address = address;
    }
    return 1;
}

mod_error_t retro_mod_load(const char *filename)
{
    FILE *fp;
    uint8_t header[MOD_HEADER_SIZE];
    uint8_t *inst_ptr;
    int i;
    uint8_t max_pat;
    uint16_t bytes_per_pattern;

    if (g_song.loaded) {
        retro_mod_unload();
    }

    memset(&g_song, 0, sizeof(g_song));

    fp = fopen(filename, "rb");
    if (!fp) return MOD_ERR_FILE_NOT_FOUND;
    (void)setvbuf(fp, g_mod_file_buffer, _IOFBF, MOD_FILE_BUFFER_SIZE);

    /* Read entire header (1084 bytes) */
    if (fread(header, 1, MOD_HEADER_SIZE, fp) != MOD_HEADER_SIZE) {
        fclose(fp);
        return MOD_ERR_INVALID_FORMAT;
    }

    /* Check signature */
    if (!mod_detect_format(&header[MOD_SIG_OFFSET], &g_song.num_channels)) {
        fclose(fp);
        return MOD_ERR_INVALID_FORMAT;
    }

    /* Song name */
    memcpy(g_song.name, &header[MOD_TITLE_OFFSET], MOD_TITLE_LENGTH);
    g_song.name[MOD_TITLE_LENGTH] = '\0';

    /* Parse 31 instrument definitions (30 bytes each starting at offset 20) */
    for (i = 0; i < MOD_MAX_INSTRUMENTS; i++) {
        mod_instrument_t *inst = &g_song.instruments[i];
        uint16_t raw_len, raw_loop_start, raw_loop_len;

        inst_ptr = &header[MOD_INST_OFFSET + i * MOD_INST_SIZE];

        memcpy(inst->name, inst_ptr, MOD_INST_NAME_LENGTH);

        /* Big-endian word values — length, loop start, loop length are in words */
        raw_len        = swap16(*(uint16_t *)(inst_ptr + 22));
        inst->finetune = inst_ptr[24] & 0x0F;
        inst->volume   = inst_ptr[25];
        if (inst->volume > 64) inst->volume = 64;
        raw_loop_start = swap16(*(uint16_t *)(inst_ptr + 26));
        raw_loop_len   = swap16(*(uint16_t *)(inst_ptr + 28));

        /* Convert from words to bytes */
        inst->length     = raw_len * 2;
        inst->loop_start = raw_loop_start * 2;
        inst->loop_length = raw_loop_len * 2;
        inst->looping    = (inst->loop_length > 2) ? 1 : 0;

        inst->data = 0; /* Will be loaded later */
        inst->gus_address = 0xFFFFFFFFUL;
    }

    /* Song length and restart position */
    g_song.song_length = header[MOD_SONGLEN_OFFSET];
    g_song.restart_pos = header[MOD_RESTART_OFFSET];
    if (g_song.restart_pos >= g_song.song_length) {
        g_song.restart_pos = 0;
    }

    /* Order table */
    memcpy(g_song.order, &header[MOD_ORDER_OFFSET], MOD_MAX_ORDERS);

    /* Find highest pattern number to determine pattern count */
    max_pat = 0;
    for (i = 0; i < MOD_MAX_ORDERS; i++) {
        if (g_song.order[i] > max_pat) {
            max_pat = g_song.order[i];
        }
    }
    g_song.num_patterns = max_pat + 1;

    /* Row size: each note is 4 bytes in the file, num_channels notes per row */
    g_song.row_size = g_song.num_channels * 5;  /* Internal: 5 bytes per note */
    bytes_per_pattern = (uint16_t)g_song.num_channels * 4 * MOD_ROWS_PER_PATTERN;

    /*
     * Load patterns
     * File format: 4 bytes per note [instrument+period | effect]
     * Internal format: 5 bytes per note [instrument, period_hi, period_lo,
     *                                     effect_cmd, effect_param]
     */
    for (i = 0; i < g_song.num_patterns; i++) {
        uint16_t internal_size;
        int row, ch;

        internal_size = (uint16_t)g_song.num_channels * 5 * MOD_ROWS_PER_PATTERN;

#ifdef __WATCOMC__
        g_song.patterns[i] = (uint8_t __far *)_fmalloc(internal_size);
#else
        g_song.patterns[i] = (uint8_t *)malloc(internal_size);
#endif
        if (!g_song.patterns[i]) {
            fclose(fp);
            return MOD_ERR_OUT_OF_MEMORY;
        }

        if (fread(g_mod_pattern_buffer, 1, bytes_per_pattern, fp) !=
            bytes_per_pattern) {
            fclose(fp);
            return MOD_ERR_INVALID_FORMAT;
        }

        /* Convert the complete raw pattern to the internal five-byte notes. */
    #ifdef __WATCOMC__
        mod_convert_pattern_asm(g_mod_pattern_buffer,
                    g_song.patterns[i],
                    (uint16_t)g_song.num_channels *
                        MOD_ROWS_PER_PATTERN);
    #else
        for (row = 0; row < MOD_ROWS_PER_PATTERN; row++) {
            uint16_t row_ofs = (uint16_t)row * g_song.num_channels * 5;
            uint16_t raw_row_ofs =
                (uint16_t)row * g_song.num_channels * 4;

            for (ch = 0; ch < g_song.num_channels; ch++) {
                uint8_t *src = &g_mod_pattern_buffer[raw_row_ofs + ch * 4];
                uint8_t __far *dst = &g_song.patterns[i][row_ofs + ch * 5];
                uint16_t period;
                uint8_t inst;

                /*
                 * MOD note format (4 bytes):
                 *   byte 0: upper 4 bits of instrument, upper 4 bits of period
                 *   byte 1: lower 8 bits of period
                 *   byte 2: lower 4 bits of instrument, effect command
                 *   byte 3: effect parameter
                 */
                inst = (src[0] & 0xF0) | ((src[2] >> 4) & 0x0F);
                period = ((uint16_t)(src[0] & 0x0F) << 8) | src[1];

                dst[0] = inst;
                dst[1] = (uint8_t)(period >> 8);
                dst[2] = (uint8_t)(period & 0xFF);
                dst[3] = src[2] & 0x0F;    /* Effect command */
                dst[4] = src[3];            /* Effect parameter */
            }
        }
#endif
    }

    /* Load sample data */
    for (i = 0; i < MOD_MAX_INSTRUMENTS; i++) {
        mod_instrument_t *inst = &g_song.instruments[i];

        if (inst->length == 0) continue;

#ifdef __WATCOMC__
        inst->data = (uint8_t __far *)_fmalloc(inst->length);
#else
        inst->data = (uint8_t *)malloc(inst->length);
#endif
        if (!inst->data) {
            fclose(fp);
            return MOD_ERR_OUT_OF_MEMORY;
        }

        /* Read sample data */
        {
#ifdef __WATCOMC__
            if (fread(inst->data, 1, inst->length, fp) != inst->length) {
                fclose(fp);
                return MOD_ERR_INVALID_FORMAT;
            }
#else
            if (fread(inst->data, 1, inst->length, fp) != inst->length) {
                fclose(fp);
                return MOD_ERR_INVALID_FORMAT;
            }
#endif
        }
    }

    fclose(fp);

    if (g_backend == MOD_BACKEND_GUS && !mod_upload_gus_instruments()) {
        retro_mod_unload();
        return MOD_ERR_OUT_OF_MEMORY;
    }

    g_song.speed = DEFAULT_SPEED;
    g_song.bpm   = DEFAULT_BPM;
    g_song.master_volume = 64;
    g_song.loaded = 1;

    return MOD_OK;
}

void retro_mod_unload(void)
{
    int i;

    if (g_song.playing) {
        retro_mod_stop();
    }

    /* Free pattern data */
    for (i = 0; i < MOD_MAX_PATTERNS; i++) {
        if (g_song.patterns[i]) {
#ifdef __WATCOMC__
            _ffree(g_song.patterns[i]);
#else
            free(g_song.patterns[i]);
#endif
            g_song.patterns[i] = 0;
        }
    }

    /* Free sample data */
    for (i = 0; i < MOD_MAX_INSTRUMENTS; i++) {
        if (g_song.instruments[i].data) {
#ifdef __WATCOMC__
            _ffree(g_song.instruments[i].data);
#else
            free(g_song.instruments[i].data);
#endif
            g_song.instruments[i].data = 0;
        }
    }

    memset(&g_song, 0, sizeof(g_song));
}

/*============================================================================
 * MOD PLAYBACK ENGINE
 *============================================================================*/

/*
 * mod_get_next_note — Read next row from current pattern into channels.
 * Called on tick 0 of each row.
 */
static void mod_get_next_note(void)
{
    uint8_t __far *pat_data;
    int ch;

    pat_data = g_song.patterns[g_song.order[g_song.seq_pos]];
    if (!pat_data) return;

    for (ch = 0; ch < g_song.num_channels; ch++) {
        mod_channel_t *c = &g_song.channels[ch];
        uint8_t __far *note_ptr = &pat_data[g_song.pat_offset + ch * 5];
        uint8_t inst;
        uint16_t period;
        uint8_t fx_cmd, fx_param;

        inst     = note_ptr[0];
        period   = ((uint16_t)note_ptr[1] << 8) | note_ptr[2];
        fx_cmd   = note_ptr[3];
        fx_param = note_ptr[4];

        c->effect_cmd   = fx_cmd;
        c->effect_param = fx_param;
        c->new_note = 0;

        /* New instrument */
        if (inst > 0 && inst <= MOD_MAX_INSTRUMENTS) {
            mod_instrument_t *si = &g_song.instruments[inst - 1];
            c->instrument  = inst;
            c->volume      = si->volume;
            c->sample_data = si->data;
            c->sample_end  = si->length;
            c->loop_start  = si->loop_start;
            c->loop_end    = si->loop_start + si->loop_length;
            c->looping     = si->looping;
        }

        /* New note (period) */
        if (period > 0) {
            /* Tone portamento (3, 5): set target instead of playing */
            if (fx_cmd == 3 || fx_cmd == 5) {
                c->porta_target = period;
            } else {
                c->period = period;
                c->sample_ofs = 0;
                c->sample_frac = 0;
                c->new_note = 1;
                c->new_note_vib = 1;

                /* Recalculate frequency */
                if (period > 0) {
                    uint32_t freq = PAL_CLOCK / (uint32_t)period;
                    c->frequency = (uint16_t)freq;
                    if (g_backend == MOD_BACKEND_SB) {
                        /* 8.8 fixed-point adder for the software mixer. */
                        c->freq_adder = (freq << 8) /
                                        (uint32_t)g_sb.mix_freq;
                    }
                }
            }
        }
    }

    /* Advance to next row */
    g_song.pat_offset += (uint16_t)g_song.num_channels * 5;
    g_song.pat_row++;

    /* End of pattern? */
    if (g_song.pat_row >= MOD_ROWS_PER_PATTERN) {
        g_song.pat_row = 0;
        g_song.pat_offset = 0;
        g_song.seq_pos++;

        if (g_song.seq_pos >= g_song.song_length) {
            g_song.seq_pos = g_song.restart_pos;
        }
    }
}

/*
 * mod_process_commands — Process first-tick (tick 0) effects.
 */
static void mod_process_commands(void)
{
    int ch;

    for (ch = 0; ch < g_song.num_channels; ch++) {
        mod_channel_t *c = &g_song.channels[ch];
        uint8_t cmd  = c->effect_cmd;
        uint8_t param = c->effect_param;
        uint8_t param_hi = param >> 4;
        uint8_t param_lo = param & 0x0F;

        switch (cmd) {
        case 0x03: /* Tone Portamento — set speed */
        case 0x05: /* Tone Porta + Volume Slide — set speed */
            if (param) {
                /* Determine direction */
                if (c->porta_target > c->period) {
                    c->porta_speed = (int8_t)param;
                } else {
                    c->porta_speed = -(int8_t)param;
                }
            }
            break;

        case 0x04: /* Vibrato — set speed/depth */
        case 0x06: /* Vibrato + Volume Slide — set speed/depth */
            if (param_hi) c->vib_speed = param_hi;
            if (param_lo) c->vib_depth = param_lo;
            if (c->new_note_vib) {
                c->vib_center = c->period;
                c->new_note_vib = 0;
            }
            break;

        case 0x07: /* Tremolo */
            if (param_hi) c->trem_speed = param_hi;
            if (param_lo) c->trem_depth = param_lo;
            c->trem_center = c->volume;
            break;

        case 0x09: /* Sample Offset */
            {
                uint16_t offset = (uint16_t)param << 8;
                if (offset < c->sample_end) {
                    c->sample_ofs = offset;
                }
            }
            break;

        case 0x0B: /* Position Jump */
            g_song.seq_pos = param;
            g_song.pat_row = 0;
            g_song.pat_offset = 0;
            /* Load new pattern (will be done on next tick 0) */
            break;

        case 0x0C: /* Set Volume */
            c->volume = (param > 64) ? 64 : param;
            break;

        case 0x0D: /* Pattern Break */
            g_song.seq_pos++;
            if (g_song.seq_pos >= g_song.song_length) {
                g_song.seq_pos = g_song.restart_pos;
            }
            /* Jump to row within next pattern */
            {
                uint8_t target_row = param;
                if (target_row >= MOD_ROWS_PER_PATTERN) target_row = 0;
                g_song.pat_row = target_row;
                g_song.pat_offset = (uint16_t)target_row * g_song.num_channels * 5;
            }
            break;

        case 0x0E: /* Extended commands */
            switch (param_hi) {
            case 0x01: /* Fine portamento up */
                c->period -= param_lo;
                if (c->period < 20) c->period = 20;
                goto recalc_freq;

            case 0x02: /* Fine portamento down */
                c->period += param_lo;
                goto recalc_freq;

            case 0x09: /* Retrigger note */
                c->retrig_count = param_lo;
                break;

            case 0x0A: /* Fine volume slide up */
                {
                    int16_t vol = (int16_t)c->volume + param_lo;
                    c->volume = (vol > 64) ? 64 : (uint8_t)vol;
                }
                break;

            case 0x0B: /* Fine volume slide down */
                {
                    int16_t vol = (int16_t)c->volume - param_lo;
                    c->volume = (vol < 0) ? 0 : (uint8_t)vol;
                }
                break;

            case 0x0E: /* Pattern delay */
                g_song.delay = param_lo * g_song.speed;
                break;
            }
            break;

        case 0x0F: /* Set Speed/Tempo */
            if (param < 32) {
                g_song.speed = param;
            } else {
                g_song.bpm = param;
                /* Recalculate samples per tick immediately */
                g_song.samples_per_tick = (uint16_t)(
                    (uint32_t)g_sb.mix_freq * 5 /
                    ((uint32_t)g_song.bpm * 2));
            }
            break;
        }
        continue;

    recalc_freq:
        /* Recalculate frequency after period change */
        if (c->period > 0) {
            uint32_t freq = PAL_CLOCK / (uint32_t)c->period;
            c->frequency = (uint16_t)freq;
            if (g_backend == MOD_BACKEND_SB) {
                c->freq_adder = (freq << 8) / (uint32_t)g_sb.mix_freq;
            }
        }
    }
}

/*
 * mod_process_continuous_commands — Process effects on every tick.
 */
static void mod_process_continuous_commands(void)
{
#ifndef __WATCOMC__
    int ch;
#endif

    /* Pattern delay */
    if (g_song.delay > 0) {
        g_song.tick_count++;
        g_song.delay--;
    }

#ifdef __WATCOMC__
    mod_process_effects_asm((void __near *)g_song.channels,
                            g_song.num_channels,
                            g_sb.mix_freq,
                            g_backend == MOD_BACKEND_SB);
#else
    for (ch = 0; ch < g_song.num_channels; ch++) {
        mod_channel_t *c = &g_song.channels[ch];
        uint8_t cmd   = c->effect_cmd;
        uint8_t param = c->effect_param;

        switch (cmd) {
        case 0x01: /* Portamento Up */
            c->period -= param;
            if (c->period < 20) c->period = 20;
            goto recalc_freq_cont;

        case 0x02: /* Portamento Down */
            c->period += param;
            goto recalc_freq_cont;

        case 0x03: /* Tone Portamento */
            goto do_tone_porta;

        case 0x04: /* Vibrato */
            goto do_vibrato;

        case 0x05: /* Tone Porta + Volume Slide */
            {
                /* Volume slide first */
                int16_t vol = (int16_t)c->volume;
                if (param >= 16) {
                    vol += (param >> 4);
                } else {
                    vol -= (param & 0x0F);
                }
                if (vol > 64) vol = 64;
                if (vol < 0) vol = 0;
                c->volume = (uint8_t)vol;
            }
            goto do_tone_porta;

        case 0x06: /* Vibrato + Volume Slide */
            {
                int16_t vol = (int16_t)c->volume;
                if (param >= 16) {
                    vol += (param >> 4);
                } else {
                    vol -= (param & 0x0F);
                }
                if (vol > 64) vol = 64;
                if (vol < 0) vol = 0;
                c->volume = (uint8_t)vol;
            }
            goto do_vibrato;

        case 0x07: /* Tremolo */
            {
                int16_t val = vibrato_table[c->trem_pos & 63];
                val = (val * (int16_t)c->trem_depth) >> 7;
                val += (int16_t)c->trem_center;
                if (val > 64) val = 64;
                if (val < 0) val = 0;
                c->volume = (uint8_t)val;
                c->trem_pos = (c->trem_pos + c->trem_speed) & 63;
            }
            break;

        case 0x0A: /* Volume Slide */
            {
                int16_t vol = (int16_t)c->volume;
                if (param >= 16) {
                    vol += (param >> 4);
                } else {
                    vol -= (param & 0x0F);
                }
                if (vol > 64) vol = 64;
                if (vol < 0) vol = 0;
                c->volume = (uint8_t)vol;
            }
            break;

        case 0x0E: /* Extended */
            if ((param >> 4) == 0x09) {
                /* Retrigger note */
                c->retrig_count--;
                if (c->retrig_count == 0) {
                    c->retrig_count = param & 0x0F;
                    c->sample_ofs = 0;
                    c->sample_frac = 0;
                    c->new_note = 1;
                }
            }
            break;
        }
        continue;

    do_tone_porta:
        {
            int16_t new_period;
            new_period = (int16_t)c->period + (int16_t)c->porta_speed;

            if (c->porta_speed > 0) {
                if (new_period >= (int16_t)c->porta_target) {
                    new_period = (int16_t)c->porta_target;
                }
            } else {
                if (new_period <= (int16_t)c->porta_target) {
                    new_period = (int16_t)c->porta_target;
                }
            }
            c->period = (uint16_t)new_period;
        }
        goto recalc_freq_cont;

    do_vibrato:
        {
            int16_t val = vibrato_table[c->vib_pos & 63];
            val = (val * (int16_t)c->vib_depth) >> 7;
            c->period = c->vib_center + (uint16_t)val;
            c->vib_pos = (c->vib_pos + c->vib_speed) & 63;
        }
        goto recalc_freq_cont;

    recalc_freq_cont:
        if (c->period > 0) {
            uint32_t freq = PAL_CLOCK / (uint32_t)c->period;
            c->frequency = (uint16_t)freq;
            if (g_backend == MOD_BACKEND_SB) {
                c->freq_adder = (freq << 8) / (uint32_t)g_sb.mix_freq;
            }
        }
    }
#endif
}

/*============================================================================
 * SOFTWARE MIXER
 *
 * Uses pre-built volume lookup table to eliminate all multiplies.
 * On DOS: dispatches to ASM inner loop for maximum performance.
 * On host: C fallback with volume table for testing.
 *============================================================================*/

#ifdef __WATCOMC__
/*
 * Fill SFX channel state into g_mix_states[] starting at index 'base'.
 * Returns the total number of active SFX channels appended.
 * Also writes back updated sample positions from the mix states
 * after the ASM mixer has run (call sfx_writeback_states for that).
 */
static uint16_t sfx_fill_states(uint16_t base, uint16_t length)
{
    uint16_t count = 0;
    int i;

    for (i = 0; i < MOD_SFX_CHANNELS; i++) {
        mod_sfx_ch_t *sfx = &g_sfx_ch[i];
        mod_mix_state_t *s = &g_mix_states[base + i];
        uint32_t adder;
        uint8_t vol;
        uint16_t slot;

        if (!sfx->active) {
            s->active = 0;
            continue;
        }

        adder = sfx->freq_adder;
        vol = sfx->volume;

        /* Procedural SFX: generate samples into per-channel buffer */
        if (g_sfx_ch_is_synth[i]) {
            uint8_t syn_slot = g_sfx_ch_synth_slot[i];
            retro_sfx_synth_fn_t fn = g_sfx_synth[syn_slot].synth_fn;
            uint16_t src_needed, written;

            /* Compute source samples needed for 'length' output samples */
            src_needed = (uint16_t)(((uint32_t)length * adder + 0xFFU) >> 8);
            if (src_needed > 512) src_needed = 512;
            if (src_needed == 0) src_needed = 1;

            /* Call synth callback */
            written = fn(g_sfx_synth_buf[i], src_needed,
                        g_sfx_ch_synth_state[i]);

            if (written == 0) {
                sfx->active = 0;
                s->active = 0;
                g_sfx_ch_is_synth[i] = 0;
                continue;
            }

            g_sfx_ch_synth_done[i] = (written < src_needed) ? 1 : 0;

            /* Point mix state at synth buffer */
            s->smp_off    = FP_OFF(g_sfx_synth_buf[i]);
            s->smp_seg    = FP_SEG(g_sfx_synth_buf[i]);
            s->smp_ofs    = 0;
            s->smp_frac   = 0;
            s->add_int    = (uint16_t)(adder >> 8);
            s->add_frac   = (uint8_t)(adder & 0xFF);
            s->smp_end    = written;
            s->loop_start = 0xFFFF;
            s->loop_end   = 0xFFFF;
            s->active     = 1;
            s->pad        = 0;
        } else {
            /* Sample-based SFX */
            if (!sfx->sample_data) {
                s->active = 0;
                continue;
            }

            s->smp_off    = FP_OFF(sfx->sample_data);
            s->smp_seg    = FP_SEG(sfx->sample_data);
            s->smp_ofs    = sfx->sample_ofs;
            s->smp_frac   = sfx->sample_frac;
            s->add_int    = (uint16_t)(adder >> 8);
            s->add_frac   = (uint8_t)(adder & 0xFF);
            s->smp_end    = sfx->sample_end;
            s->loop_start = sfx->loop_start;
            s->loop_end   = sfx->loop_end;
            s->active     = 1;
            s->pad        = 0;
        }

        /* Per-channel volume table for SFX slot */
        slot = base + i;
        if (vol != g_near_vol_cached_ch[slot]) {
            g_near_vol_cached_ch[slot] = vol;
            _fmemcpy(g_near_vol_ch[slot],
                     g_vol_table + (uint16_t)vol * 256, 256);
        }
        s->vol_near = (uint16_t)(void __near *)g_near_vol_ch[slot];

        count++;
    }
    return count;
}

/*
 * Write back updated positions from mix states to SFX channel structs.
 * Also deactivate SFX channels that reached sample end (non-looping).
 */
static void sfx_writeback_states(uint16_t base)
{
    int i;
    for (i = 0; i < MOD_SFX_CHANNELS; i++) {
        mod_mix_state_t *s = &g_mix_states[base + i];
        mod_sfx_ch_t *sfx = &g_sfx_ch[i];

        if (!sfx->active) continue;

        /* Synth channels: deactivate if callback reported done */
        if (g_sfx_ch_is_synth[i]) {
            if (g_sfx_ch_synth_done[i]) {
                sfx->active = 0;
                g_sfx_ch_is_synth[i] = 0;
            }
            /* Don't writeback sample position — synth manages its own state */
            continue;
        }

        sfx->sample_ofs  = s->smp_ofs;
        sfx->sample_frac = s->smp_frac;

        /* If a non-looping SFX reached sample end, deactivate it */
        if (sfx->loop_start == 0xFFFF && sfx->sample_ofs >= sfx->sample_end) {
            sfx->active = 0;
        }
    }
}
#endif /* __WATCOMC__ */

/*
 * mod_fill_buffer — Mix all channels into a mono 8-bit unsigned buffer.
 *
 * DOS path: Fills mod_mix_state_t array with per-channel state, then
 * calls mod_mix_all_asm() once for all channels.  Per-channel vol tables
 * eliminate 256-byte _fmemcpy between channels.
 *
 * Host path: C fallback with per-sample table lookup (unchanged).
 */
static void mod_fill_buffer(uint8_t __far *buffer, uint16_t length)
{
    uint16_t i;
    int ch;

#ifdef __WATCOMC__
    /* ---- Pre-fill channel state array for all-in-one ASM mixer ---- */
    for (ch = 0; ch < g_song.num_channels; ch++) {
        mod_channel_t *c = &g_song.channels[ch];
        mod_mix_state_t *s = &g_mix_states[ch];
        uint32_t adder;
        uint8_t  combined_vol;

        if (!c->sample_data || c->volume == 0 || c->freq_adder == 0) {
            s->active = 0;
            continue;
        }

        adder = c->freq_adder;

        /* Far pointer decomposition */
        s->smp_off = FP_OFF(c->sample_data);
        s->smp_seg = FP_SEG(c->sample_data);
        s->smp_ofs = c->sample_ofs;
        s->smp_frac = c->sample_frac;
        s->add_int  = (uint16_t)(adder >> 8);
        s->add_frac = (uint8_t)(adder & 0xFF);
        s->smp_end  = c->sample_end;
        s->loop_start = c->looping ? c->loop_start : 0xFFFF;
        s->loop_end   = c->looping ? c->loop_end   : 0xFFFF;
        s->active = 1;

        /* Per-channel volume table (only copied when volume changes) */
        combined_vol = (uint8_t)(((uint16_t)c->volume * g_song.master_volume) >> 6);
        if (combined_vol > 64) combined_vol = 64;
        if (combined_vol != g_near_vol_cached_ch[ch]) {
            g_near_vol_cached_ch[ch] = combined_vol;
            _fmemcpy(g_near_vol_ch[ch],
                     g_vol_table + (uint16_t)combined_vol * 256, 256);
        }
        s->vol_near = (uint16_t)(void __near *)g_near_vol_ch[ch];
    }

    /* Append SFX channels after MOD channels */
    sfx_fill_states(g_song.num_channels, length);
    {
        /* Enable interpolation if config enabled AND rate is high enough */
        uint16_t interp = (g_song.interpolation && g_sb.mix_freq >= 16000) ? 1 : 0;
        uint16_t total_ch = g_song.num_channels + MOD_SFX_CHANNELS;
        mod_mix_all_asm(buffer, length,
                        (void __near *)g_mix_states, total_ch,
                        (int16_t __near *)g_mix_buf16, interp);
    }

    /* Retrieve updated positions from MOD channel state structs */
    for (ch = 0; ch < g_song.num_channels; ch++) {
        if (g_mix_states[ch].active) {
            g_song.channels[ch].sample_ofs  = g_mix_states[ch].smp_ofs;
            g_song.channels[ch].sample_frac = g_mix_states[ch].smp_frac;
        }
    }

    /* Write back SFX positions */
    sfx_writeback_states(g_song.num_channels);

#else
    /* ---- C fallback (host testing) — 16-bit accumulation + clip ---- */
    {
        int16_t *mbuf = (int16_t *)g_mix_buf16;
        int first_active = 1;

        for (ch = 0; ch < g_song.num_channels; ch++) {
            mod_channel_t *c = &g_song.channels[ch];
            uint32_t adder;
            uint16_t add_int;
            uint8_t  add_frac;
            uint8_t  combined_vol;

            if (!c->sample_data || c->volume == 0 || c->freq_adder == 0)
                continue;

            adder = c->freq_adder;
            add_int  = (uint16_t)(adder >> 8);
            add_frac = (uint8_t)(adder & 0xFF);

            combined_vol = (uint8_t)(((uint16_t)c->volume * g_song.master_volume) >> 6);
            if (combined_vol > 64) combined_vol = 64;
            vol_table_load_row(combined_vol);

            {
                uint16_t smp_ofs  = c->sample_ofs;
                uint8_t  smp_frac = c->sample_frac;

                for (i = 0; i < length; i++) {
                    int16_t sample;

                    if (smp_ofs >= c->sample_end) {
                        if (c->looping) {
                            smp_ofs = c->loop_start;
                        } else {
                            /* Fill rest with 0 for write-only, leave for additive */
                            if (first_active) {
                                for (; i < length; i++) mbuf[i] = 0;
                            }
                            break;
                        }
                    }

                    sample = g_near_vol[(uint8_t)c->sample_data[smp_ofs]];

                    /* Linear interpolation (C fallback, matches ASM interp) */
                    if (g_song.interpolation && g_sb.mix_freq >= 16000 && smp_ofs + 1 < c->sample_end) {
                        int8_t s0 = (int8_t)c->sample_data[smp_ofs];
                        int8_t s1 = (int8_t)c->sample_data[smp_ofs + 1];
                        int diff = (int)s1 - (int)s0;
                        int correction = (diff * smp_frac) >> 8;
                        int8_t blended = (int8_t)(s0 + correction);
                        sample = g_near_vol[(uint8_t)blended];
                    }

                    if (first_active) {
                        mbuf[i] = sample;  /* Write (replaces clear) */
                    } else {
                        mbuf[i] += sample; /* Accumulate 16-bit */
                    }

                    {
                        uint16_t new_frac = (uint16_t)smp_frac + add_frac;
                        smp_frac = (uint8_t)(new_frac & 0xFF);
                        smp_ofs += add_int + (uint16_t)(new_frac >> 8);
                    }

                    if (c->looping && smp_ofs >= c->loop_end) {
                        smp_ofs = c->loop_start + (smp_ofs - c->loop_end);
                    }
                }

                c->sample_ofs  = smp_ofs;
                c->sample_frac = smp_frac;
            }
            if (first_active) first_active = 0;
        }

        /* Convert 16-bit mix buffer → 8-bit unsigned DMA buffer (clip) */
        if (first_active) {
            /* No channels active — fill with unsigned silence */
            memset(buffer, 0x80, length);
        } else {
            for (i = 0; i < length; i++) {
                int16_t val = mbuf[i];
                if (val > 127) val = 127;
                if (val < -128) val = -128;
                buffer[i] = (uint8_t)((int8_t)val ^ 0x80);
            }
        }
    }
#endif
}

/*
 * mod_fill_buffer_stereo — Mix into stereo 8-bit unsigned buffer.
 * Channels alternate L/R based on classic Amiga panning (LRRL).
 *
 * DOS path: Two-pass through the optimized ASM mono mixer (one for
 * left channels, one for right), then an ASM interleaved conversion
 * merges both 16-bit buffers into the DMA output.
 *
 * Host path: C fallback with per-sample mixing.
 */
static void mod_fill_buffer_stereo(uint8_t __far *buffer, uint16_t length)
{
    uint16_t i;
    int ch;

#ifdef __WATCOMC__
    uint16_t interp = (g_song.interpolation && g_sb.mix_freq >= 16000) ? 1 : 0;

    /* Pre-zero both mix buffers (handles sides with no active channels) */
    memset(g_mix_buf16, 0, length * sizeof(int16_t));
    memset(g_mix_buf16_r, 0, length * sizeof(int16_t));

    /* Build state array for ALL channels (same as mono path) */
    for (ch = 0; ch < g_song.num_channels; ch++) {
        mod_channel_t *c = &g_song.channels[ch];
        mod_mix_state_t *s = &g_mix_states[ch];
        uint32_t adder;
        uint8_t  combined_vol;

        if (!c->sample_data || c->volume == 0 || c->freq_adder == 0) {
            s->active = 0;
            continue;
        }

        adder = c->freq_adder;
        s->smp_off  = FP_OFF(c->sample_data);
        s->smp_seg  = FP_SEG(c->sample_data);
        s->smp_ofs  = c->sample_ofs;
        s->smp_frac = c->sample_frac;
        s->add_int  = (uint16_t)(adder >> 8);
        s->add_frac = (uint8_t)(adder & 0xFF);
        s->smp_end  = c->sample_end;
        s->loop_start = c->looping ? c->loop_start : 0xFFFF;
        s->loop_end   = c->looping ? c->loop_end   : 0xFFFF;

        /* Per-channel volume table */
        combined_vol = (uint8_t)(((uint16_t)c->volume * g_song.master_volume) >> 6);
        if (combined_vol > 64) combined_vol = 64;
        if (combined_vol != g_near_vol_cached_ch[ch]) {
            g_near_vol_cached_ch[ch] = combined_vol;
            _fmemcpy(g_near_vol_ch[ch],
                     g_vol_table + (uint16_t)combined_vol * 256, 256);
        }
        s->vol_near = (uint16_t)(void __near *)g_near_vol_ch[ch];

        /* Active only for LEFT channels in pass 1 */
        s->active = (c->left_vol > 0) ? 1 : 0;
    }

    /* Append SFX channels — active for LEFT in pass 1 (pan < 255) */
    sfx_fill_states(g_song.num_channels, length);
    {
        uint16_t total_ch = g_song.num_channels + MOD_SFX_CHANNELS;
        int si;

        for (si = 0; si < MOD_SFX_CHANNELS; si++) {
            if (g_sfx_ch[si].active) {
                /* Pan < 255 means some left component; center (128) = both */
                g_mix_states[g_song.num_channels + si].active =
                    (g_sfx_ch[si].pan < 255) ? 1 : 0;
            }
        }

        for (ch = 0; ch < total_ch; ch++) {
            g_stereo_start_ofs[ch] = g_mix_states[ch].smp_ofs;
            g_stereo_start_frac[ch] = g_mix_states[ch].smp_frac;
        }

        /* Pass 1: Mix left channels into mix_buf16 (NULL dma = skip conversion) */
        mod_mix_all_asm((uint8_t __far *)0L, length,
                        (void __near *)g_mix_states, total_ch,
                        (int16_t __near *)g_mix_buf16, interp);

        for (ch = 0; ch < total_ch; ch++) {
            g_stereo_left_ofs[ch] = g_mix_states[ch].smp_ofs;
            g_stereo_left_frac[ch] = g_mix_states[ch].smp_frac;
            g_mix_states[ch].smp_ofs = g_stereo_start_ofs[ch];
            g_mix_states[ch].smp_frac = g_stereo_start_frac[ch];
        }

        /* Flip active flags: deactivate L, activate R */
        for (ch = 0; ch < g_song.num_channels; ch++) {
            mod_channel_t *c = &g_song.channels[ch];
            if (c->sample_data && c->volume > 0 && c->freq_adder > 0) {
                g_mix_states[ch].active = (c->right_vol > 0) ? 1 : 0;
            }
        }
        /* Flip SFX active flags for RIGHT pass */
        for (si = 0; si < MOD_SFX_CHANNELS; si++) {
            if (g_sfx_ch[si].active) {
                /* Pan > 0 means some right component; center (128) = both */
                g_mix_states[g_song.num_channels + si].active =
                    (g_sfx_ch[si].pan > 0) ? 1 : 0;
            }
        }

        /* Pass 2: Mix right channels into mix_buf16_r (NULL dma = skip conversion) */
        mod_mix_all_asm((uint8_t __far *)0L, length,
                        (void __near *)g_mix_states, total_ch,
                        (int16_t __near *)g_mix_buf16_r, interp);

        /* Left-only channels did not advance in pass 2. */
        for (ch = 0; ch < g_song.num_channels; ch++) {
            mod_channel_t *c = &g_song.channels[ch];
            if (c->left_vol > 0 && c->right_vol == 0) {
                g_mix_states[ch].smp_ofs = g_stereo_left_ofs[ch];
                g_mix_states[ch].smp_frac = g_stereo_left_frac[ch];
            }
        }
        for (si = 0; si < MOD_SFX_CHANNELS; si++) {
            uint16_t slot = g_song.num_channels + si;
            if (g_sfx_ch[si].active && g_sfx_ch[si].pan == 0) {
                g_mix_states[slot].smp_ofs = g_stereo_left_ofs[slot];
                g_mix_states[slot].smp_frac = g_stereo_left_frac[slot];
            }
        }
    }

    /* Retrieve updated positions from MOD channels */
    for (ch = 0; ch < g_song.num_channels; ch++) {
        mod_channel_t *c = &g_song.channels[ch];
        if (c->sample_data && c->volume > 0 && c->freq_adder > 0) {
            c->sample_ofs  = g_mix_states[ch].smp_ofs;
            c->sample_frac = g_mix_states[ch].smp_frac;
        }
    }

    /* Write back SFX positions */
    sfx_writeback_states(g_song.num_channels);

    /* Interleaved conversion: L + R 16-bit → interleaved 8-bit unsigned */
    mod_stereo_convert_asm(buffer, length,
                           (int16_t __near *)g_mix_buf16,
                           (int16_t __near *)g_mix_buf16_r);

#else
    /* ---- C fallback (host testing) ---- */
    {
    uint16_t stereo_length = length * 2;

    for (ch = 0; ch < g_song.num_channels; ch++) {
        mod_channel_t *c = &g_song.channels[ch];
        uint16_t smp_ofs;
        uint8_t smp_frac;
        uint32_t adder;
        uint8_t __far *smp_data;
        uint8_t pan_left, pan_right;
        uint16_t add_int;
        uint8_t  add_frac;
        uint8_t  combined_vol;

        if (!c->sample_data || c->volume == 0 || c->freq_adder == 0)
            continue;

        smp_ofs  = c->sample_ofs;
        smp_frac = c->sample_frac;
        adder    = c->freq_adder;
        smp_data = c->sample_data;
        pan_left  = c->left_vol;
        pan_right = c->right_vol;

        /* Pre-compute step */
        add_int  = (uint16_t)(adder >> 8);
        add_frac = (uint8_t)(adder & 0xFF);

        /* Pre-combine volume */
        combined_vol = (uint8_t)(((uint16_t)c->volume * g_song.master_volume) >> 6);
        if (combined_vol > 64) combined_vol = 64;

        /* Load volume row to near memory */
        vol_table_load_row(combined_vol);

        for (i = 0; i < length; i++) {
            int16_t sample;
            int16_t mixed_l, mixed_r;
            uint16_t buf_idx = i * 2;

            if (smp_ofs >= c->sample_end) {
                if (c->looping) {
                    smp_ofs = c->loop_start;
                } else {
                    break;
                }
            }

            /* Volume table lookup (no multiply!) */
            sample = g_near_vol[(uint8_t)smp_data[smp_ofs]];

            /* Left channel */
            if (pan_left) {
                mixed_l = (int8_t)buffer[buf_idx] + sample;
                if (mixed_l > 127) mixed_l = 127;
                if (mixed_l < -128) mixed_l = -128;
                buffer[buf_idx] = (uint8_t)(int8_t)mixed_l;
            }

            /* Right channel */
            if (pan_right) {
                mixed_r = (int8_t)buffer[buf_idx + 1] + sample;
                if (mixed_r > 127) mixed_r = 127;
                if (mixed_r < -128) mixed_r = -128;
                buffer[buf_idx + 1] = (uint8_t)(int8_t)mixed_r;
            }

            {
                uint16_t new_frac = (uint16_t)smp_frac + add_frac;
                smp_frac = (uint8_t)(new_frac & 0xFF);
                smp_ofs += add_int + (uint16_t)(new_frac >> 8);
            }

            if (c->looping && smp_ofs >= c->loop_end) {
                smp_ofs = c->loop_start + (smp_ofs - c->loop_end);
            }
        }

        c->sample_ofs  = smp_ofs;
        c->sample_frac = smp_frac;
    }

    /* Convert signed to unsigned — word-at-a-time */
    {
        uint16_t __far *wbuf = (uint16_t __far *)buffer;
        uint16_t wlen = stereo_length >> 1;
        for (i = 0; i < wlen; i++) {
            wbuf[i] ^= 0x8080u;
        }
        if (stereo_length & 1) buffer[stereo_length - 1] ^= 0x80;
    }
    } /* end C fallback */
#endif
}

/*============================================================================
 * DMA HALF MIXER
 *
 * Called from retro_mod_service() after the ISR publishes a completed half.
 * Processes tracker ticks and fills that explicit DMA buffer half.
 *============================================================================*/

static void mod_advance_tick(void)
{
    g_song.tick_count--;
    if (g_song.tick_count == 0) {
        g_song.tick_count = g_song.speed;
        mod_get_next_note();
        mod_process_commands();
    }
    mod_process_continuous_commands();
    g_song.tick_samples_left = g_song.samples_per_tick;
}

static uint8_t mod_gus_volume(const mod_channel_t *channel)
{
    uint16_t volume = (uint16_t)channel->volume * g_song.master_volume;

    volume >>= 6;
    return volume > 64 ? 64 : (uint8_t)volume;
}

static uint32_t mod_gus_frequency(const mod_channel_t *channel)
{
    return channel->frequency;
}

static void mod_sync_gus_channels(void)
{
    int ch;
    uint16_t start_count = 0;
    uint16_t update_count = 0;

    for (ch = 0; ch < g_song.num_channels; ch++) {
        mod_channel_t *channel = &g_song.channels[ch];
        mod_instrument_t *instrument;
        uint8_t volume;

        if (channel->new_note) {
            retro_gus_voice_start_t *start;
            uint16_t end_offset;
            uint8_t looping;

            channel->new_note = 0;
            channel->gus_synced = 0;
            if (channel->instrument == 0 ||
                channel->instrument > MOD_MAX_INSTRUMENTS) {
                retro_gus_voice_stop((uint8_t)ch);
                continue;
            }

            instrument = &g_song.instruments[channel->instrument - 1];
            if (instrument->gus_address == 0xFFFFFFFFUL ||
                instrument->length == 0 || channel->period == 0) {
                retro_gus_voice_stop((uint8_t)ch);
                continue;
            }

            looping = channel->looping &&
                      channel->loop_start < channel->loop_end &&
                      channel->loop_end <= channel->sample_end;
            end_offset = looping ? channel->loop_end : channel->sample_end;
            if (channel->sample_ofs >= end_offset) {
                if (looping) {
                    channel->sample_ofs = channel->loop_start;
                } else {
                    retro_gus_voice_stop((uint8_t)ch);
                    continue;
                }
            }

            start = &g_gus_starts[start_count++];
            start->start = instrument->gus_address;
            start->loop_start = instrument->gus_address +
                                (looping ? channel->loop_start : 0);
            start->end = instrument->gus_address + end_offset;
            start->position = instrument->gus_address + channel->sample_ofs;
            start->frequency = mod_gus_frequency(channel);
            start->volume = mod_gus_volume(channel);
            start->pan = channel->right_vol ? 15 : 0;
            start->looping = looping;
            start->voice = (uint8_t)ch;
        } else if (channel->gus_synced) {
            retro_gus_voice_update_t *update =
                &g_gus_updates[update_count];

            update->flags = 0;
            if (channel->period != channel->gus_period) {
                channel->gus_period = channel->period;
                update->frequency = channel->frequency;
                update->flags |= RETRO_GUS_UPDATE_FREQUENCY;
            }

            volume = mod_gus_volume(channel);
            if (volume != channel->gus_volume) {
                channel->gus_volume = volume;
                update->volume = volume;
                update->flags |= RETRO_GUS_UPDATE_VOLUME;
            }
            if (update->flags != 0) {
                update->voice = (uint8_t)ch;
                update->reserved = 0;
                update_count++;
            }
        }
    }

    if (retro_gus_voice_start_batch(g_gus_starts, start_count) ==
        RETRO_GUS_OK) {
        for (ch = 0; ch < start_count; ch++) {
            retro_gus_voice_start_t *start = &g_gus_starts[ch];
            mod_channel_t *channel = &g_song.channels[start->voice];

            channel->gus_period = channel->period;
            channel->gus_volume = start->volume;
            channel->gus_synced = 1;
        }
    } else {
        for (ch = 0; ch < start_count; ch++) {
            retro_gus_voice_stop(g_gus_starts[ch].voice);
        }
    }

    retro_gus_voice_update_batch(g_gus_updates, update_count);
}

static void mod_fill_half(uint8_t half)
{
    uint8_t __far *target;
    uint16_t samples_needed;
    uint16_t segment;

    if (!g_song.playing) return;

    /* Determine output pointer and total samples to fill */
    target = g_dma.buffer;
    if (half & 1) {
        target += g_dma.half_size;
    }

    if (g_sb.stereo) {
        samples_needed = g_dma.half_size / 2;  /* 2 bytes per stereo sample */
    } else {
        samples_needed = g_dma.half_size;
    }

    /*
     * Fill the buffer by processing MOD ticks as needed.
    * Each tick produces samples_per_tick samples. The DMA half may
     * span multiple ticks (fast BPM) or a single tick may span multiple
    * service calls (slow BPM). tick_samples_left tracks the residual.
     */
    while (samples_needed > 0) {
        /* Advance to next MOD tick when current one is exhausted */
        if (g_song.tick_samples_left == 0) {
            mod_advance_tick();
        }

        /* Mix a segment: the smaller of what the tick has and what we need */
        segment = samples_needed;
        if (segment > g_song.tick_samples_left)
            segment = g_song.tick_samples_left;

        if (g_sb.stereo) {
            mod_fill_buffer_stereo(target, segment);
            target += segment * 2;
        } else {
            mod_fill_buffer(target, segment);
            target += segment;
        }

        samples_needed -= segment;
        g_song.tick_samples_left -= segment;
    }

}

/*============================================================================
 * BLASTER ENVIRONMENT VARIABLE PARSER
 *
 * DOSBox sets BLASTER=A220 I7 D1 H5 T6 with SB configuration.
 * Parse this to auto-detect settings when not specified by user.
 *============================================================================*/

static void parse_blaster_env(void)
{
    const char *blaster = getenv("BLASTER");
    if (!blaster) return;

    while (*blaster) {
        char key = *blaster++;

        if (key == 'A' || key == 'a') {
            /* Hex base address */
            uint16_t val = 0;
            while ((*blaster >= '0' && *blaster <= '9') ||
                   (*blaster >= 'a' && *blaster <= 'f') ||
                   (*blaster >= 'A' && *blaster <= 'F')) {
                val <<= 4;
                if (*blaster >= '0' && *blaster <= '9')
                    val |= *blaster - '0';
                else if (*blaster >= 'a' && *blaster <= 'f')
                    val |= *blaster - 'a' + 10;
                else
                    val |= *blaster - 'A' + 10;
                blaster++;
            }
            if (!g_sb.base) g_sb.base = val;
        } else if (key == 'I' || key == 'i') {
            /* Decimal IRQ */
            uint8_t val = 0;
            while (*blaster >= '0' && *blaster <= '9') {
                val = val * 10 + (*blaster - '0');
                blaster++;
            }
            if (!g_sb.irq) g_sb.irq = val;
        } else if (key == 'D' || key == 'd') {
            /* Decimal DMA channel */
            uint8_t val = 0;
            while (*blaster >= '0' && *blaster <= '9') {
                val = val * 10 + (*blaster - '0');
                blaster++;
            }
            if (!g_sb.dma) g_sb.dma = val;
        } else {
            /* Skip unknown key's value */
            while (*blaster && *blaster != ' ') blaster++;
        }
        /* Skip spaces */
        while (*blaster == ' ') blaster++;
    }
}

/*============================================================================
 * PUBLIC API IMPLEMENTATION
 *============================================================================*/

mod_error_t retro_mod_init(const mod_config_t *config)
{
    int found = 0;
    mod_backend_t requested_backend = MOD_BACKEND_AUTO;

    memset(&g_song, 0, sizeof(g_song));
    memset(&g_sb, 0, sizeof(g_sb));
    memset(&g_dma, 0, sizeof(g_dma));
    g_backend = MOD_BACKEND_AUTO;
    g_gus_bpm = 0;

    /* Clear SFX state */
    memset(g_sfx_defs, 0, sizeof(g_sfx_defs));
    memset(g_sfx_registered, 0, sizeof(g_sfx_registered));
    memset(g_sfx_ch, 0, sizeof(g_sfx_ch));

    /* Clear procedural SFX state */
    memset(g_sfx_synth, 0, sizeof(g_sfx_synth));
    memset(g_sfx_synth_used, 0, sizeof(g_sfx_synth_used));
    memset(g_sfx_to_synth, 0xFF, sizeof(g_sfx_to_synth));
    memset(g_sfx_ch_is_synth, 0, sizeof(g_sfx_ch_is_synth));
    memset(g_sfx_ch_synth_done, 0, sizeof(g_sfx_ch_synth_done));

    /* Apply configuration or defaults */
    if (config) {
        g_sb.base     = config->sb_base;
        g_sb.irq      = config->sb_irq;
        g_sb.dma      = config->sb_dma;
        g_sb.mix_freq = config->mix_freq;
        g_sb.stereo   = config->stereo;
        g_song.master_volume  = config->master_volume;
        g_song.interpolation  = config->interpolation;
        requested_backend     = config->backend;
    }

    if (requested_backend > MOD_BACKEND_GUS) {
        return MOD_ERR_NO_SOUNDCARD;
    }

    if (requested_backend != MOD_BACKEND_SB) {
        if (retro_gus_init(NULL) == RETRO_GUS_OK) {
            g_backend = MOD_BACKEND_GUS;
            g_sb.mix_freq = (uint16_t)retro_gus_output_rate(
                retro_gus_get_active_voices());
            if (g_song.master_volume == 0) g_song.master_volume = 64;
            return MOD_OK;
        }
        if (requested_backend == MOD_BACKEND_GUS) {
            return MOD_ERR_NO_SOUNDCARD;
        }
    }

    g_backend = MOD_BACKEND_SB;

    /* Try BLASTER env for any unset values */
    parse_blaster_env();

    /* Defaults for unset values */
    if (g_sb.irq == 0) g_sb.irq = 5;
    if (g_sb.dma == 0) g_sb.dma = 1;
    if (g_song.master_volume == 0) g_song.master_volume = 64;

    /* Detect Sound Blaster */
    if (g_sb.base) {
        /* Try specified base */
        found = sb_reset(g_sb.base);
    } else {
        /* Auto-detect: try standard base addresses */
        static const uint16_t bases[] = {
            0x220, 0x240, 0x260, 0x280, 0x210, 0x230, 0x250, 0x270
        };
        int i;
        for (i = 0; i < 8; i++) {
            if (sb_reset(bases[i])) {
                g_sb.base = bases[i];
                found = 1;
                break;
            }
        }
    }

    if (!found) return MOD_ERR_NO_SOUNDCARD;

    /* Get DSP version */
    sb_get_version();

    /* Set mixer volume to maximum for audible output */
#ifdef __WATCOMC__
    if (g_sb.version_major >= 4) {
        /* SB16: set master and voice volume to max (5-bit: 0xF8) */
        sb_write_mixer(0x30, 0xF8);  /* Master left */
        sb_write_mixer(0x31, 0xF8);  /* Master right */
        sb_write_mixer(0x32, 0xF8);  /* Voice/DAC left */
        sb_write_mixer(0x33, 0xF8);  /* Voice/DAC right */
    } else if (g_sb.version_major >= 3) {
        /* SB Pro: set master and voice to max (4-bit L:R packed) */
        sb_write_mixer(0x22, 0xEE);  /* Master volume */
        sb_write_mixer(0x04, 0xEE);  /* Voice volume */
    }
#endif

    /* Enable stereo on SB Pro+ if requested */
    if (g_sb.stereo && g_sb.version_major >= 3) {
        sb_write_mixer(0x0E, 0x02);  /* Enable stereo */
    } else {
        g_sb.stereo = 0;  /* Force mono if hardware doesn't support */
    }

    /* Build volume lookup table (16KB, needed before benchmark + refills) */
    if (!vol_table_init()) {
        return MOD_ERR_OUT_OF_MEMORY;
    }

    /* Auto-detect mix frequency by benchmarking the actual mixer */
    if (g_sb.mix_freq == 0) {
#ifdef __WATCOMC__
        g_sb.mix_freq = benchmark_mixer();
#else
        g_sb.mix_freq = DEFAULT_MIX_FREQ;
#endif
    }

    /* Allocate DMA buffer */
    if (!sb_alloc_dma()) {
        vol_table_free();
        return MOD_ERR_DMA_ALLOC;
    }

    return MOD_OK;
}

void retro_mod_shutdown(void)
{
    if (g_song.playing) {
        retro_mod_stop();
    }

    /* Stop all SFX */
    memset(g_sfx_ch, 0, sizeof(g_sfx_ch));

    retro_mod_unload();

    if (g_backend == MOD_BACKEND_GUS) {
        retro_gus_shutdown();
        g_backend = MOD_BACKEND_AUTO;
        g_gus_bpm = 0;
        memset(&g_sb, 0, sizeof(g_sb));
        return;
    }

    vol_table_free();
    sb_free_dma();

    /* Reset SB to clean state */
    if (g_sb.base) {
        sb_reset(g_sb.base);
    }

    memset(&g_sb, 0, sizeof(g_sb));
    g_backend = MOD_BACKEND_AUTO;
}

mod_error_t retro_mod_play(void)
{
    int ch;

    if (!g_song.loaded) return MOD_ERR_NOT_LOADED;
    if (g_song.playing) return MOD_ERR_ALREADY_PLAYING;

    /* Initialize channel panning (Amiga-style LRRL pattern) */
    for (ch = 0; ch < g_song.num_channels; ch++) {
        mod_channel_t *c = &g_song.channels[ch];
        memset(c, 0, sizeof(*c));

        /* Classic Amiga panning: channels 0,3 = left; 1,2 = right */
        /* For 4ch: L R R L, for 8ch: L R R L L R R L */
        if ((ch % 4) == 0 || (ch % 4) == 3) {
            c->left_vol = 255;
            c->right_vol = 0;
        } else {
            c->left_vol = 0;
            c->right_vol = 255;
        }
    }

    /* Reset playback state */
    g_song.seq_pos = 0;
    g_song.pat_row = 0;
    g_song.pat_offset = 0;
    g_song.tick_count = 1;  /* Force immediate tick 0 on first refill */
    g_song.speed = DEFAULT_SPEED;
    g_song.bpm = DEFAULT_BPM;
    g_song.delay = 0;

    /* Compute initial samples per tick from default BPM */
    g_song.samples_per_tick = (uint16_t)(
        (uint32_t)g_sb.mix_freq * 5 / ((uint32_t)DEFAULT_BPM * 2));
    g_song.tick_samples_left = 0;  /* Force tick processing on first fill */

    g_song.playing = 1;

    g_refill_half = MOD_REFILL_NONE;
    g_mixing_half = MOD_REFILL_NONE;
    g_refill_overruns = 0;
    g_dma.current_half = 0;

    if (g_backend == MOD_BACKEND_GUS) {
        mod_advance_tick();
        mod_sync_gus_channels();
        if (retro_gus_timer_start(g_song.bpm) != RETRO_GUS_OK) {
            g_song.playing = 0;
            return MOD_ERR_NO_SOUNDCARD;
        }
        g_gus_bpm = g_song.bpm;
        return MOD_OK;
    }

    /* Turn on SB speaker */
#ifdef __WATCOMC__
    sb_write_dsp(0xD1);

    /* Pre-fill both DMA buffer halves with audio before starting */
    mod_fill_half(0);
    mod_fill_half(1);

    /* Start DMA and SB playback */
    sb_hook_irq();
    sb_program_dma();
    sb_start_dma();
#endif

    return MOD_OK;
}

void retro_mod_stop(void)
{
    if (!g_song.playing) return;

    g_song.playing = 0;

    if (g_backend == MOD_BACKEND_GUS) {
        int ch;

        retro_gus_timer_stop();
        for (ch = 0; ch < g_song.num_channels; ch++) {
            retro_gus_voice_stop((uint8_t)ch);
        }
        g_gus_bpm = 0;
        return;
    }

#ifdef __WATCOMC__
    sb_stop_dma();
    sb_unhook_irq();

    /* Turn off speaker */
    sb_write_dsp(0xD3);
#endif

    g_refill_half = MOD_REFILL_NONE;
    g_mixing_half = MOD_REFILL_NONE;
}

mod_error_t retro_mod_play_sfx_only(void)
{
    if (g_song.playing) return MOD_ERR_ALREADY_PLAYING;
    if (g_backend == MOD_BACKEND_GUS) return MOD_ERR_UNSUPPORTED;

    /* No MOD channels — mixer only processes SFX channels */
    g_song.num_channels = 0;
    g_song.speed = DEFAULT_SPEED;
    g_song.bpm = DEFAULT_BPM;
    g_song.samples_per_tick = (uint16_t)(
        (uint32_t)g_sb.mix_freq * 5 / ((uint32_t)DEFAULT_BPM * 2));
    g_song.tick_samples_left = 0;
    g_song.tick_count = 1;
    g_song.playing = 1;

    g_refill_half = MOD_REFILL_NONE;
    g_mixing_half = MOD_REFILL_NONE;
    g_refill_overruns = 0;
    g_dma.current_half = 0;

#ifdef __WATCOMC__
    sb_write_dsp(0xD1);

    mod_fill_half(0);
    mod_fill_half(1);

    sb_hook_irq();
    sb_program_dma();
    sb_start_dma();
#endif

    return MOD_OK;
}

int retro_mod_is_playing(void)
{
    return g_song.playing;
}

mod_backend_t retro_mod_get_backend(void)
{
    return g_backend;
}

int retro_mod_service(void)
{
    uint8_t half;
    uint16_t flags;

    if (g_backend == MOD_BACKEND_GUS) {
        uint8_t ticks = retro_gus_timer_take_ticks();
        uint8_t serviced = ticks;

        while (ticks--) {
            mod_advance_tick();
            if (g_song.bpm != g_gus_bpm) {
                retro_gus_timer_set_bpm(g_song.bpm);
                g_gus_bpm = g_song.bpm;
            }
            mod_sync_gus_channels();
        }
        return serviced != 0;
    }

    flags = mod_irq_save_disable();
    half = g_refill_half;
    if (half == MOD_REFILL_NONE) {
        mod_irq_restore(flags);
        return 0;
    }
    g_refill_half = MOD_REFILL_NONE;
    g_mixing_half = half;
    mod_irq_restore(flags);

    mod_fill_half(half);

    flags = mod_irq_save_disable();
    g_mixing_half = MOD_REFILL_NONE;
    mod_irq_restore(flags);
    return 1;
}

uint16_t retro_mod_get_refill_overruns(void)
{
    uint16_t flags;
    uint16_t overruns;

    if (g_backend == MOD_BACKEND_GUS) {
        return retro_gus_get_timer_overruns();
    }

    flags = mod_irq_save_disable();
    overruns = g_refill_overruns;
    mod_irq_restore(flags);
    return overruns;
}

void retro_mod_set_volume(uint8_t volume)
{
    int ch;

    g_song.master_volume = (volume > 64) ? 64 : volume;
    if (g_backend == MOD_BACKEND_GUS && g_song.playing) {
        for (ch = 0; ch < g_song.num_channels; ch++) {
            mod_channel_t *channel = &g_song.channels[ch];

            if (channel->gus_synced) {
                channel->gus_volume = mod_gus_volume(channel);
                retro_gus_voice_set_volume((uint8_t)ch,
                                           channel->gus_volume);
            }
        }
    }
}

void retro_mod_get_song_info(mod_song_info_t *info)
{
    int i;

    if (!info) return;

    memcpy(info->name, g_song.name, MOD_NAME_LENGTH + 1);
    info->num_channels  = g_song.num_channels;
    info->num_patterns  = g_song.num_patterns;
    info->song_length   = g_song.song_length;
    info->restart_pos   = g_song.restart_pos;

    for (i = 0; i < MOD_MAX_ORDERS; i++) {
        info->order[i] = g_song.order[i];
    }
}

uint8_t retro_mod_get_position(void)
{
    return g_song.seq_pos;
}

uint8_t retro_mod_get_row(void)
{
    return g_song.pat_row;
}

uint8_t retro_mod_get_pattern(void)
{
    return g_song.order[g_song.seq_pos];
}

void retro_mod_get_channel_info(uint8_t channel, mod_channel_info_t *info)
{
    if (!info || channel >= g_song.num_channels) return;

    info->volume      = g_song.channels[channel].volume;
    info->period      = g_song.channels[channel].period;
    info->instrument  = g_song.channels[channel].instrument;
    info->effect_cmd  = g_song.channels[channel].effect_cmd;
    info->effect_param = g_song.channels[channel].effect_param;
}

void retro_mod_set_position(uint8_t position)
{
    if (position >= g_song.song_length) return;

    _disable();
    g_song.seq_pos = position;
    g_song.pat_row = 0;
    g_song.pat_offset = 0;
    g_song.tick_count = 1;
    _enable();
}

uint16_t retro_mod_get_mix_freq(void)
{
    return g_sb.mix_freq;
}

/*============================================================================
 * SFX (SOUND EFFECTS) IMPLEMENTATION
 *============================================================================*/

mod_error_t retro_sfx_register(uint8_t sfx_id, const mod_sfx_def_t *def)
{
    if (sfx_id >= MOD_MAX_SFX || !def || !def->data || def->length == 0)
        return MOD_ERR_INVALID_FORMAT;

    g_sfx_defs[sfx_id] = *def;
    g_sfx_registered[sfx_id] = 1;
    g_sfx_to_synth[sfx_id] = 0xFF;  /* Clear any synth registration */
    return MOD_OK;
}

mod_error_t retro_sfx_register_synth(uint8_t sfx_id,
                                      const mod_sfx_synth_def_t *def)
{
    int i, slot = -1;

    if (sfx_id >= MOD_MAX_SFX || !def || !def->synth_fn)
        return MOD_ERR_INVALID_FORMAT;
    if (def->state_size > SFX_SYNTH_STATE_SIZE)
        return MOD_ERR_INVALID_FORMAT;

    /* Reuse existing slot if this sfx_id already has a synth */
    if (g_sfx_to_synth[sfx_id] != 0xFF) {
        slot = g_sfx_to_synth[sfx_id];
    } else {
        /* Find free synth slot */
        for (i = 0; i < MOD_MAX_SYNTH_SFX; i++) {
            if (!g_sfx_synth_used[i]) { slot = i; break; }
        }
        if (slot < 0) return MOD_ERR_OUT_OF_MEMORY;
    }

    g_sfx_synth[slot] = *def;
    g_sfx_synth_used[slot] = 1;
    g_sfx_to_synth[sfx_id] = (uint8_t)slot;

    /* Clear sample-based registration for this slot */
    g_sfx_registered[sfx_id] = 0;

    return MOD_OK;
}

int8_t retro_sfx_play(uint8_t sfx_id, uint8_t volume,
                       uint8_t priority, uint8_t pan)
{
    mod_sfx_ch_t *best = 0;
    int best_idx = -1;
    uint8_t lowest_pri = 255;
    int i;
    uint8_t is_synth = 0;
    uint8_t synth_slot = 0xFF;

    if (sfx_id >= MOD_MAX_SFX)
        return -1;

    /* Check if synth or sample-based */
    synth_slot = g_sfx_to_synth[sfx_id];
    if (synth_slot != 0xFF) {
        is_synth = 1;
    } else if (!g_sfx_registered[sfx_id]) {
        return -1;
    }

    /* Find free channel, or steal lowest priority */
    for (i = 0; i < MOD_SFX_CHANNELS; i++) {
        if (!g_sfx_ch[i].active) {
            best = &g_sfx_ch[i];
            best_idx = i;
            break;  /* Prefer free channel */
        }
        if (g_sfx_ch[i].priority < lowest_pri) {
            lowest_pri = g_sfx_ch[i].priority;
            best = &g_sfx_ch[i];
            best_idx = i;
        }
    }

    /* All channels busy with higher priority */
    if (best_idx < 0 || (best->active && priority < best->priority))
        return -1;

    if (is_synth) {
        const mod_sfx_synth_def_t *sdef = &g_sfx_synth[synth_slot];
        uint32_t freq = (uint32_t)sdef->sample_rate;
        uint32_t adder = (freq << 8) / (uint32_t)g_sb.mix_freq;

        if (volume == 0) volume = sdef->default_vol;
        if (volume > 64) volume = 64;

        _disable();

        best->active      = 1;
        best->sfx_id      = sfx_id;
        best->priority    = priority;
        best->volume      = volume;
        best->pan         = pan;
        best->sample_ofs  = 0;
        best->sample_frac = 0;
        best->freq_adder  = adder;
        best->sample_data = (const uint8_t __far *)g_sfx_synth_buf[best_idx];
        best->sample_end  = 0;
        best->loop_start  = 0xFFFF;
        best->loop_end    = 0xFFFF;

        /* Copy init state and set synth flags */
        memcpy(g_sfx_ch_synth_state[best_idx],
               sdef->init_state, sdef->state_size);
        g_sfx_ch_is_synth[best_idx] = 1;
        g_sfx_ch_synth_slot[best_idx] = synth_slot;
        g_sfx_ch_synth_done[best_idx] = 0;

        _enable();
    } else {
        const mod_sfx_def_t *def = &g_sfx_defs[sfx_id];
        uint32_t freq = (uint32_t)def->default_freq;
        uint32_t adder = (freq << 8) / (uint32_t)g_sb.mix_freq;

        if (volume == 0) volume = def->default_vol;
        if (volume > 64) volume = 64;

        _disable();

        best->active      = 1;
        best->sfx_id      = sfx_id;
        best->priority    = priority;
        best->volume      = volume;
        best->pan         = pan;
        best->sample_ofs  = 0;
        best->sample_frac = 0;
        best->freq_adder  = adder;
        best->sample_data = def->data;
        best->sample_end  = def->length;
        best->loop_start  = def->loop_start;
        best->loop_end    = def->loop_end;

        g_sfx_ch_is_synth[best_idx] = 0;

        _enable();
    }

    return (int8_t)best_idx;
}

int8_t retro_sfx_play_simple(uint8_t sfx_id, uint8_t priority)
{
    return retro_sfx_play(sfx_id, 0, priority, 128);
}

void retro_sfx_stop(uint8_t channel)
{
    if (channel < MOD_SFX_CHANNELS) {
        _disable();
        g_sfx_ch[channel].active = 0;
        g_sfx_ch_is_synth[channel] = 0;
        _enable();
    }
}

void retro_sfx_stop_all(void)
{
    int i;
    _disable();
    for (i = 0; i < MOD_SFX_CHANNELS; i++) {
        g_sfx_ch[i].active = 0;
        g_sfx_ch_is_synth[i] = 0;
    }
    _enable();
}

int retro_sfx_is_playing(uint8_t channel)
{
    if (channel >= MOD_SFX_CHANNELS) return 0;
    return g_sfx_ch[channel].active;
}
