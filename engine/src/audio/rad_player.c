/*
 * Retro Game Engine - Reality Adlib Tracker (RAD) Player
 *
 * Supports RAD v1.0 and v2.1 tune files.
 *
 * Optimised for 8086/8088:
 *   - OPL shadow-register ops are macros (no function-call overhead)
 *   - FX reset is inlined
 *   - rad_update() skips inactive riffs and effects entirely
 *   - Division by 64 replaced with >>6; div-by-10 with multiply-shift
 */
#include <retro/rad_player.h>
#include <retro/opl.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

#include <conio.h>
#include <dos.h>

/*============================================================================
 * CONSTANTS
 *============================================================================*/

#define RAD_TRACKS        100
#define RAD_CHANNELS      9
#define RAD_TRACK_LINES   64
#define RAD_RIFF_TRACKS   10
#define RAD_INSTRUMENTS   127

#define RAD_MAX_FILE_SIZE 65535u  /* 64KB max RAD file size */

/* Command numbers */
#define CM_PORTA_UP       0x1
#define CM_PORTA_DN       0x2
#define CM_TONE_SLIDE     0x3
#define CM_TONE_VOL_SLIDE 0x5
#define CM_VOL_SLIDE      0xA
#define CM_SET_VOL        0xC
#define CM_JUMP_LINE      0xD
#define CM_SET_SPEED      0xF
#define CM_IGNORE         ('I' - 55)
#define CM_MULTIPLIER     ('M' - 55)
#define CM_RIFF           ('R' - 55)
#define CM_TRANSPOSE      ('T' - 55)
#define CM_FEEDBACK       ('U' - 55)
#define CM_VOLUME         ('V' - 55)

#define FLAG_KEY_ON   (1u << 0)
#define FLAG_KEY_OFF  (1u << 1)
#define FLAG_KEYED_ON (1u << 2)

#define PIT_FREQ        1193182UL
#define PIT_CMD_PORT    0x43
#define PIT_CH0_PORT    0x40
#define BIOS_TIMER_VEC  0x08
#define BIOS_TICK_RATE  65536UL

/*============================================================================
 * TABLES
 *============================================================================*/

static const int8_t __far g_note_size[] = { 0, 2, 1, 3, 1, 3, 2, 4 };
static const uint16_t __far g_chan_offsets3[9] = {
    0x000, 0x001, 0x002, 0x100, 0x101, 0x102, 0x006, 0x007, 0x008
};
static const uint16_t __far g_chn2_offsets3[9] = {
    0x003, 0x004, 0x005, 0x103, 0x104, 0x105, 0x106, 0x107, 0x108
};
static const uint16_t __far g_note_freq[] = {
    0x16B, 0x181, 0x198, 0x1B0, 0x1CA, 0x1E5,
    0x202, 0x220, 0x241, 0x263, 0x287, 0x2AE
};
static const uint16_t __far g_op_offsets2[9][2] = {
    { 0x003, 0x000 }, { 0x004, 0x001 }, { 0x005, 0x002 },
    { 0x00B, 0x008 }, { 0x00C, 0x009 }, { 0x00D, 0x00A },
    { 0x013, 0x010 }, { 0x014, 0x011 }, { 0x015, 0x012 }
};
static const uint16_t __far g_op_offsets3[9][4] = {
    { 0x00B, 0x008, 0x003, 0x000 },
    { 0x00C, 0x009, 0x004, 0x001 },
    { 0x00D, 0x00A, 0x005, 0x002 },
    { 0x10B, 0x108, 0x103, 0x100 },
    { 0x10C, 0x109, 0x104, 0x101 },
    { 0x10D, 0x10A, 0x105, 0x102 },
    { 0x113, 0x110, 0x013, 0x010 },
    { 0x114, 0x111, 0x014, 0x011 },
    { 0x115, 0x112, 0x015, 0x012 }
};
static const uint8_t __far g_alg_carriers[7][4] = {
    { 1, 0, 0, 0 },
    { 1, 1, 0, 0 },
    { 1, 0, 0, 0 },
    { 1, 0, 0, 1 },
    { 1, 0, 1, 0 },
    { 1, 0, 1, 1 },
    { 1, 1, 1, 1 }
};

/*============================================================================
 * INLINE MACROS  (eliminate function-call overhead on 8086)
 *
 * On 8086 with Watcom -oc, each function call costs ~20-30 cycles for
 * push/pop/call/ret.  The shadow-register ops are called 50+ times per
 * ISR tick, so inlining them saves 1000+ cycles per tick.
 *============================================================================*/

/* Forward-declare globals referenced by macros (defined below). */
static retro_opl_t __far g_opl;  /* Only used for init/detect, not hot path */
static uint8_t g_use_opl3;
static uint8_t __far g_opl3_regs[512];

/*============================================================================
 * DIRECT OPL I/O  (bypass retro_opl library in ISR hot path)
 *
 * The retro_opl_write() function does its OWN cache check (redundant since
 * RAD already checks g_opl3_regs[]) and then calls opl_raw_write() which
 * uses a 36-iteration loop for the data delay.  On an 8088 at 4.77 MHz:
 *
 *   - 2 extra function calls (retro_opl_write + opl_raw_write) = ~80 cycles
 *   - Redundant cache lookup + compare                         = ~30 cycles
 *   - 36-read loop with INC/CMP/JNZ overhead                   = ~540 cycles
 *
 * By writing directly to the port with unrolled delays we eliminate all of
 * that overhead.  Data delay is reduced from 36 to 24 reads (OPL2 spec:
 * 23 µs; at ~1 µs per ISA-bus read on XT, 24 reads provides margin).
 *
 * Savings: ~30% less time per actual OPL write × ~20 writes/tick.
 *============================================================================*/

static uint16_t g_opl_port = 0x388;

/*
 * Bank 0 OPL write — fully inlined via #pragma aux.
 *
 * Every call site gets pure OUT/IN instructions with zero function-call
 * overhead (no PUSH, CALL, RET).  Saves ~48 cycles per OPL write on 8088.
 *
 * Parameters: port in DX, reg in AL, val in AH.
 * Sequence: OUT reg → 3×IN index delay → OUT val → 15×IN data delay.
 *
 * OPL2 spec: 3.3 µs index, 23 µs data.
 * 8088 @ 4.77 MHz: ~1.68 µs per IN → 5.0 µs index, 25.2 µs data.
 */
void rad_opl_wr(uint16_t port, uint8_t reg, uint8_t val);
#pragma aux rad_opl_wr = \
    "out dx, al"       \
    "in al, dx"        \
    "in al, dx"        \
    "in al, dx"        \
    "inc dx"           \
    "mov al, ah"       \
    "out dx, al"       \
    "dec dx"           \
    "in al, dx"        \
    "in al, dx"        \
    "in al, dx"        \
    "in al, dx"        \
    "in al, dx"        \
    "in al, dx"        \
    "in al, dx"        \
    "in al, dx"        \
    "in al, dx"        \
    "in al, dx"        \
    "in al, dx"        \
    "in al, dx"        \
    "in al, dx"        \
    "in al, dx"        \
    "in al, dx"        \
    parm [dx] [al] [ah] \
    modify [al];

/*
 * Bank 1 (OPL3 secondary) write — inlined, port+2 / port+3 addressing.
 * Caller passes g_opl_port+2 in DX.
 */
void rad_opl_wr2(uint16_t port2, uint8_t reg, uint8_t val);
#pragma aux rad_opl_wr2 = \
    "out dx, al"       \
    "in al, dx"        \
    "in al, dx"        \
    "in al, dx"        \
    "inc dx"           \
    "mov al, ah"       \
    "out dx, al"       \
    "in al, dx"        \
    "in al, dx"        \
    "in al, dx"        \
    parm [dx] [al] [ah] \
    modify [al dx];

/*
 * Shadow-register write.  Skips the I/O entirely when the cached value
 * already matches, which is the common case.  No bounds check — callers
 * always use registers in [0x000..0x1FF].
 *
 * The macro calls the direct-port functions above, bypassing retro_opl
 * entirely (no redundant cache, no function-call chain, unrolled delays).
 */
#define RAD_SET_OPL3(r, v) do { \
    uint16_t _r_ = (r); uint8_t _v_ = (v); \
    if (g_opl3_regs[_r_] != _v_) { \
        g_opl3_regs[_r_] = _v_; \
        if (_r_ >= 0x100) { \
            if (g_use_opl3) \
                rad_opl_wr2(g_opl_port + 2, (uint8_t)(_r_ - 0x100), _v_); \
        } else { \
            rad_opl_wr(g_opl_port, (uint8_t)_r_, _v_); \
        } \
    } \
} while(0)

/* Shadow-register read — direct array access, zero overhead. */
#define RAD_GET_OPL3(r) (g_opl3_regs[(uint16_t)(r)])

/* Inline FX reset — 3 zero stores, no call/ret overhead. */
#define RAD_RESET_FX(p) do { \
    (p)->port_slide = 0; (p)->vol_slide = 0; (p)->tone_slide_dir = 0; \
} while(0)

/* Quick non-zero test for any active effect. */
#define RAD_HAS_FX(p) \
    ((uint8_t)(p)->port_slide | (uint8_t)(p)->vol_slide | \
     (uint8_t)(p)->tone_slide_dir)

/*
 * Unsigned division by 10 for uint8_t values, using multiply-shift.
 * Replaces the 8086 DIV instruction (80-190 cycles) with MUL+SHR (~30 cycles).
 *   q = (x * 205) >> 11        (exact for 0..255)
 *   r = x - q * 10
 */
#define RAD_DIV10(x)  ((uint8_t)(((uint16_t)(x) * 205u) >> 11))
#define RAD_MOD10(x)  ((uint8_t)((x) - RAD_DIV10(x) * 10u))

/*============================================================================
 * TYPES
 *============================================================================*/

typedef struct {
    uint8_t feedback[2];
    uint8_t panning[2];
    uint8_t algorithm;
    uint8_t detune;
    uint8_t volume;
    uint8_t riff_speed;
    uint8_t *riff;
    uint8_t operators[4][5];
} rad_instrument_t;

typedef struct {
    int8_t port_slide;
    int8_t vol_slide;
    uint16_t tone_slide_freq;
    uint8_t tone_slide_oct;
    uint8_t tone_slide_speed;
    int8_t tone_slide_dir;
} rad_fx_t;

typedef struct {
    rad_fx_t fx;
    uint8_t *track;
    uint8_t *track_start;
    uint8_t line;
    uint8_t speed;
    uint8_t speed_cnt;
    int8_t transpose_oct;
    int8_t transpose_note;
    uint8_t last_instrument;
    uint8_t updated;
} rad_riff_t;

typedef struct {
    uint8_t last_instrument;
    rad_instrument_t *instrument;
    uint8_t volume;
    uint8_t detune_a;
    uint8_t detune_b;
    uint8_t key_flags;
    uint16_t curr_freq;
    int8_t curr_octave;
    rad_fx_t fx;
    rad_riff_t riff;
    rad_riff_t iriff;
} rad_channel_t;

typedef enum {
    SRC_NONE,
    SRC_RIFF,
    SRC_IRIFF
} rad_source_t;

/*============================================================================
 * GLOBAL STATE
 *============================================================================*/

/* g_opl, g_use_opl3, g_opl3_regs forward-declared above for macros */
static uint8_t g_opl_type = OPL_TYPE_NONE;

static uint8_t *g_rad_data = NULL;
static uint32_t g_rad_size = 0;

static uint8_t g_initialized = 0;
static uint8_t g_loaded = 0;
static uint8_t g_playing = 0;
static uint8_t g_paused = 0;
static uint8_t g_looping = 1;

static int g_version = 0;
static uint16_t g_pit_divisor = 0;
static const uint8_t *g_description = NULL;

static rad_instrument_t __far g_instruments[RAD_INSTRUMENTS];
static int g_num_instruments = 0;
static rad_channel_t __far g_channels[RAD_CHANNELS];

static uint8_t *g_order_list = NULL;
static uint8_t g_order_list_size = 0;

/* Track/riff pointer tables — far storage to save ~760B DGROUP */
static struct {
    uint8_t *tracks[RAD_TRACKS];
    uint8_t *riffs[RAD_RIFF_TRACKS][RAD_CHANNELS];
} __far g_track_data;
#define g_tracks     g_track_data.tracks
#define g_riffs      g_track_data.riffs

static int g_num_tracks = 0;
static uint8_t *g_track = NULL;

static uint32_t g_play_time = 0;
static uint8_t g_speed = 6;
static uint8_t g_speed_cnt = 1;
static uint8_t g_order = 0;
static uint8_t g_line = 0;
static int8_t g_line_jump = -1;
static int8_t g_entrances = 0;
static uint8_t g_master_vol = 64;

static int8_t g_note_num = 0;
static int8_t g_octave_num = 0;
static uint8_t g_inst_num = 0;
static uint8_t g_effect_num = 0;
static uint8_t g_param = 0;

static void (__interrupt __far *g_old_timer_isr)(void) = NULL;
static uint16_t g_timer_divisor = 0;
static uint32_t g_bios_tick_accum = 0;

/*============================================================================
 * INTERNAL HELPERS
 *============================================================================*/

static void rad_silence_all(void)
{
    uint8_t ch;

    for (ch = 0; ch < RAD_CHANNELS; ch++) {
        uint16_t o1 = g_use_opl3 ? g_chan_offsets3[ch] : 0;
        uint16_t o2 = g_use_opl3 ? g_chn2_offsets3[ch] : ch;

        if (g_use_opl3) {
            RAD_SET_OPL3(0xB0 + o1, RAD_GET_OPL3(0xB0 + o1) & ~0x20);
        }
        RAD_SET_OPL3(0xB0 + o2, RAD_GET_OPL3(0xB0 + o2) & ~0x20);
    }
}

static void rad_load_inst_multiplier(int ch, int op, uint8_t mult)
{
    uint16_t reg = 0x20 + g_op_offsets3[ch][op];
    RAD_SET_OPL3(reg, (RAD_GET_OPL3(reg) & 0xF0) | (mult & 15));
}

static void rad_load_inst_volume(int ch, int op, uint8_t vol)
{
    uint16_t reg = 0x40 + g_op_offsets3[ch][op];
    RAD_SET_OPL3(reg, (RAD_GET_OPL3(reg) & 0xC0) | ((vol & 0x3F) ^ 0x3F));
}

static void rad_load_inst_feedback(int ch, int which, uint8_t fb)
{
    uint16_t reg;

    if (which == 0) {
        reg = 0xC0 + g_chn2_offsets3[ch];
    } else {
        reg = 0xC0 + g_chan_offsets3[ch];
    }

    RAD_SET_OPL3(reg, (RAD_GET_OPL3(reg) & 0x31) | ((fb & 7) << 1));
}

static void rad_set_volume(int channum, uint8_t vol)
{
    rad_channel_t *chan = &g_channels[channum];
    rad_instrument_t *inst = chan->instrument;
    uint8_t alg;
    int i, num_ops;

    if (!inst) return;

    if (vol > 64) vol = 64;
    chan->volume = vol;

    /* Skip multiply when master volume is 100% (the common case). */
    if (g_master_vol != 64)
        vol = (uint8_t)(((uint16_t)vol * g_master_vol) >> 6);
    alg = inst->algorithm;
    num_ops = g_use_opl3 ? 4 : 2;

    for (i = 0; i < num_ops; i++) {
        uint8_t *op = inst->operators[i];
        if (!g_alg_carriers[alg][i]) continue;

        {
            uint8_t opvol = (uint8_t)((((uint16_t)((op[1] & 63) ^ 63) * vol)) >> 6);
            uint16_t reg = 0x40 + (g_use_opl3 ? g_op_offsets3[channum][i]
                                              : g_op_offsets2[channum][i]);
            RAD_SET_OPL3(reg, (RAD_GET_OPL3(reg) & 0xC0) | (opvol ^ 0x3F));
        }
    }
}

static void rad_load_instrument_opl3(int channum)
{
    rad_channel_t *chan = &g_channels[channum];
    const rad_instrument_t *inst = chan->instrument;
    uint8_t alg;
    int i;

    if (!inst) return;

    alg = inst->algorithm;
    chan->volume = inst->volume;
    chan->detune_a = (inst->detune + 1) >> 1;
    chan->detune_b = inst->detune >> 1;

    if (g_use_opl3 && channum < 6) {
        uint8_t mask = (uint8_t)(1 << channum);
        uint8_t val = RAD_GET_OPL3(0x104);
        uint8_t want = (alg == 2 || alg == 3) ? mask : 0;
        RAD_SET_OPL3(0x104, (val & ~mask) | want);
    }

    if (g_use_opl3) {
        RAD_SET_OPL3(0xC0 + g_chan_offsets3[channum],
                     (uint8_t)(((inst->panning[1] ^ 3) << 4) |
                              (inst->feedback[1] << 1) |
                              ((alg == 3 || alg == 5 || alg == 6) ? 1 : 0)));
        RAD_SET_OPL3(0xC0 + g_chn2_offsets3[channum],
                     (uint8_t)(((inst->panning[0] ^ 3) << 4) |
                              (inst->feedback[0] << 1) |
                              ((alg == 1 || alg == 6) ? 1 : 0)));
    } else {
        RAD_SET_OPL3(0xC0 + channum,
                     (uint8_t)(((inst->panning[0] ^ 3) << 4) |
                              (inst->feedback[0] << 1) |
                              ((alg == 1) ? 1 : 0)));
    }

    for (i = 0; i < (g_use_opl3 ? 4 : 2); i++) {
        static const uint8_t blank[] = { 0, 0x3F, 0, 0xF0, 0 };
        const uint8_t *op = (alg < 2 && i >= 2) ? blank : inst->operators[i];
        uint16_t reg = g_use_opl3 ? g_op_offsets3[channum][i]
                                  : g_op_offsets2[channum][i];
        uint16_t vol = (uint16_t)(~op[1] & 0x3F);

        if (g_alg_carriers[alg][i]) {
            vol = (vol * inst->volume) >> 6;
            if (g_master_vol != 64)
                vol = (vol * g_master_vol) >> 6;
        }

        RAD_SET_OPL3(reg + 0x20, op[0]);
        RAD_SET_OPL3(reg + 0x40, (uint8_t)((op[1] & 0xC0) | ((vol ^ 0x3F) & 0x3F)));
        RAD_SET_OPL3(reg + 0x60, op[2]);
        RAD_SET_OPL3(reg + 0x80, op[3]);
        RAD_SET_OPL3(reg + 0xE0, op[4]);
    }
}

static void rad_play_note_opl3(int channum, int8_t octave, int8_t note)
{
    rad_channel_t *chan = &g_channels[channum];
    uint16_t o1, o2;
    uint16_t freq, frq2;
    uint8_t op4;

    if (g_use_opl3) {
        o1 = g_chan_offsets3[channum];
        o2 = g_chn2_offsets3[channum];
    } else {
        o1 = 0;
        o2 = channum;
    }

    if (chan->key_flags & FLAG_KEY_OFF) {
        chan->key_flags &= ~(FLAG_KEY_OFF | FLAG_KEYED_ON);
        if (g_use_opl3) {
            RAD_SET_OPL3(0xB0 + o1, RAD_GET_OPL3(0xB0 + o1) & ~0x20);
        }
        RAD_SET_OPL3(0xB0 + o2, RAD_GET_OPL3(0xB0 + o2) & ~0x20);
    }

    if (note > 12) return;

    op4 = (uint8_t)(g_use_opl3 && chan->instrument && chan->instrument->algorithm >= 2);

    freq = g_note_freq[note - 1];
    frq2 = freq;

    chan->curr_freq = freq;
    chan->curr_octave = octave;

    freq = (uint16_t)(freq + chan->detune_a);
    frq2 = (uint16_t)(frq2 - chan->detune_b);

    if (op4) {
        RAD_SET_OPL3(0xA0 + o1, (uint8_t)(frq2 & 0xFF));
    }
    RAD_SET_OPL3(0xA0 + o2, (uint8_t)(freq & 0xFF));

    if (chan->key_flags & FLAG_KEY_ON) {
        chan->key_flags = (chan->key_flags & ~FLAG_KEY_ON) | FLAG_KEYED_ON;
    }

    if (op4) {
        RAD_SET_OPL3(0xB0 + o1, (uint8_t)((frq2 >> 8) | (octave << 2) |
                                          ((chan->key_flags & FLAG_KEYED_ON) ? 0x20 : 0)));
    } else if (g_use_opl3) {
        RAD_SET_OPL3(0xB0 + o1, 0);
    }

    RAD_SET_OPL3(0xB0 + o2, (uint8_t)((freq >> 8) | (octave << 2) |
                                      ((chan->key_flags & FLAG_KEYED_ON) ? 0x20 : 0)));
}

static void rad_portamento(uint16_t channum, rad_fx_t *fx, int8_t amount, uint8_t toneslide)
{
    rad_channel_t *chan = &g_channels[channum];
    uint16_t freq = chan->curr_freq;
    uint8_t oct = (uint8_t)chan->curr_octave;
    uint16_t frq2;
    uint16_t chan_offset;

    freq = (uint16_t)(freq + amount);

    if (freq < 0x156) {
        if (oct > 0) {
            oct--;
            freq = (uint16_t)(freq + (0x2AE - 0x156));
        } else {
            freq = 0x156;
        }
    } else if (freq > 0x2AE) {
        if (oct < 7) {
            oct++;
            freq = (uint16_t)(freq - (0x2AE - 0x156));
        } else {
            freq = 0x2AE;
        }
    }

    if (toneslide) {
        if (amount >= 0) {
            if (oct > fx->tone_slide_oct || (oct == fx->tone_slide_oct && freq >= fx->tone_slide_freq)) {
                freq = fx->tone_slide_freq;
                oct = fx->tone_slide_oct;
            }
        } else {
            if (oct < fx->tone_slide_oct || (oct == fx->tone_slide_oct && freq <= fx->tone_slide_freq)) {
                freq = fx->tone_slide_freq;
                oct = fx->tone_slide_oct;
            }
        }
    }

    chan->curr_freq = freq;
    chan->curr_octave = (int8_t)oct;

    frq2 = (uint16_t)(freq - chan->detune_b);
    freq = (uint16_t)(freq + chan->detune_a);

    chan_offset = g_use_opl3 ? g_chn2_offsets3[channum] : channum;
    RAD_SET_OPL3(0xA0 + chan_offset, (uint8_t)(freq & 0xFF));
    RAD_SET_OPL3(0xB0 + chan_offset, (uint8_t)(((freq >> 8) & 3) | (oct << 2) |
                                              (RAD_GET_OPL3(0xB0 + chan_offset) & 0xE0)));

    if (g_use_opl3) {
        chan_offset = g_chan_offsets3[channum];
        RAD_SET_OPL3(0xA0 + chan_offset, (uint8_t)(frq2 & 0xFF));
        RAD_SET_OPL3(0xB0 + chan_offset, (uint8_t)(((frq2 >> 8) & 3) | (oct << 2) |
                                                  (RAD_GET_OPL3(0xB0 + chan_offset) & 0xE0)));
    }
}

static void rad_get_slide_dir(int channum, rad_fx_t *fx)
{
    rad_channel_t *chan = &g_channels[channum];
    int8_t speed = (int8_t)fx->tone_slide_speed;

    if (speed > 0) {
        uint8_t oct = fx->tone_slide_oct;
        uint16_t freq = fx->tone_slide_freq;
        uint16_t oldfreq = chan->curr_freq;
        uint8_t oldoct = (uint8_t)chan->curr_octave;

        if (oldoct > oct) {
            speed = (int8_t)(-speed);
        } else if (oldoct == oct) {
            if (oldfreq > freq) speed = (int8_t)(-speed);
            else if (oldfreq == freq) speed = 0;
        }
    }

    fx->tone_slide_dir = speed;
}

static void rad_continue_fx(int channum, rad_fx_t *fx)
{
    rad_channel_t *chan = &g_channels[channum];

    if (fx->port_slide) {
        rad_portamento((uint16_t)channum, fx, fx->port_slide, 0);
    }

    if (fx->vol_slide) {
        int8_t vol = (int8_t)chan->volume;
        vol = (int8_t)(vol - fx->vol_slide);
        if (vol < 0) vol = 0;
        rad_set_volume(channum, (uint8_t)vol);
    }

    if (fx->tone_slide_dir) {
        rad_portamento((uint16_t)channum, fx, fx->tone_slide_dir, 1);
    }
}

static void rad_transpose(int8_t note, int8_t octave)
{
    if (g_note_num >= 1 && g_note_num <= 12) {
        int8_t toct = (int8_t)(octave - 3);
        if (toct != 0) {
            g_octave_num = (int8_t)(g_octave_num + toct);
            if (g_octave_num < 0) g_octave_num = 0;
            else if (g_octave_num > 7) g_octave_num = 7;
        }

        {
            int8_t tnot = (int8_t)(note - 12);
            if (tnot != 0) {
                g_note_num = (int8_t)(g_note_num + tnot);
                if (g_note_num < 1) {
                    g_note_num = (int8_t)(g_note_num + 12);
                    if (g_octave_num > 0) g_octave_num--;
                    else g_note_num = 1;
                }
            }
        }
    }
}

static uint8_t rad_unpack_note(uint8_t **s, uint8_t *last_instrument)
{
    uint8_t chanid = *(*s)++;
    uint8_t note = 0;

    g_inst_num = 0;
    g_effect_num = 0;
    g_param = 0;

    if (g_version >= 2) {
        if (chanid & 0x40) {
            uint8_t n = *(*s)++;
            note = (uint8_t)(n & 0x7F);
            if (n & 0x80) {
                g_inst_num = *last_instrument;
            }
        }

        if (chanid & 0x20) {
            g_inst_num = *(*s)++;
            *last_instrument = g_inst_num;
        }

        if (chanid & 0x10) {
            g_effect_num = *(*s)++;
            g_param = *(*s)++;
        }
    } else {
        uint8_t n = *(*s)++;
        note = (uint8_t)(n & 0x7F);
        if (n & 0x80) g_inst_num = 16;

        n = *(*s)++;
        g_inst_num |= (uint8_t)(n >> 4);
        if (g_inst_num) *last_instrument = g_inst_num;

        g_effect_num = (uint8_t)(n & 0x0F);
        if (g_effect_num) g_param = *(*s)++;
    }

    g_note_num = (int8_t)(note & 15);
    g_octave_num = (int8_t)(note >> 4);

    return (uint8_t)((chanid & 0x80) != 0);
}

static uint8_t *rad_get_track(void)
{
    uint8_t track_num;

    if (g_order >= g_order_list_size) {
        if (!g_looping) return NULL;
        g_order = 0;
    }

    track_num = g_order_list[g_order];

    if (track_num & 0x80) {
        g_order = (uint8_t)(track_num & 0x7F);
        track_num = (uint8_t)(g_order_list[g_order] & 0x7F);
    }

    if (track_num >= RAD_TRACKS) return NULL;
    return g_tracks[track_num];
}

static uint8_t *rad_skip_to_line(uint8_t *trk, uint8_t linenum, uint8_t chan_riff)
{
    while (trk) {
        uint8_t lineid = *trk;
        if ((lineid & 0x7F) >= linenum) return trk;
        if (lineid & 0x80) break;
        trk++;

        {
            uint8_t chanid;
            do {
                chanid = *trk++;
                if (g_version >= 2) {
                    trk += g_note_size[(chanid >> 4) & 7];
                } else if (trk[1] & 0x0F) {
                    trk += 3;
                } else {
                    trk += 2;
                }
            } while (!(chanid & 0x80) && !chan_riff);
        }
    }

    return NULL;
}

static void rad_play_note(int channum, int8_t notenum, int8_t octave,
                          uint16_t instnum, uint8_t cmd, uint8_t param,
                          rad_source_t src, int op);

static void rad_tick_riff(int channum, rad_riff_t *riff, uint8_t chan_riff)
{
    uint8_t lineid;

    riff->updated = 1;

    if (riff->speed_cnt == 0) {
        RAD_RESET_FX(&riff->fx);
        return;
    }

    riff->speed_cnt--;
    if (riff->speed_cnt > 0) return;
    riff->speed_cnt = riff->speed;

    {
        uint8_t line = riff->line++;
        if (riff->line >= RAD_TRACK_LINES) {
            riff->speed_cnt = 0;
            RAD_RESET_FX(&riff->fx);  /* clear FX so skip-check is safe */
        }

        RAD_RESET_FX(&riff->fx);

        if (riff->track && ((*riff->track & 0x7F) == line)) {
            uint8_t *trk = riff->track;
            lineid = *trk++;

            riff->updated = 0;

            if (chan_riff) {
                rad_unpack_note(&trk, &riff->last_instrument);
                rad_transpose(riff->transpose_note, riff->transpose_oct);
                rad_play_note(channum, g_note_num, g_octave_num, g_inst_num,
                              g_effect_num, g_param, SRC_RIFF, 0);
            } else {
                uint8_t last;
                do {
                    int col = *trk & 15;
                    last = rad_unpack_note(&trk, &riff->last_instrument);
                    if (g_effect_num != CM_IGNORE) {
                        rad_transpose(riff->transpose_note, riff->transpose_oct);
                    }
                    rad_play_note(channum, g_note_num, g_octave_num, g_inst_num,
                                  g_effect_num, g_param, SRC_IRIFF,
                                  (col > 0) ? ((col - 1) & 3) : 0);
                } while (!last);
            }

            if (riff->updated) return;
            riff->updated = 1;

            if (lineid & 0x80) trk = NULL;
            riff->track = trk;
        }
    }

    if (!riff->track) return;

    {
        uint8_t *trk = riff->track;
        uint8_t dummy_inst = 0;

        if ((*trk++ & 0x7F) != riff->line) return;
        rad_unpack_note(&trk, &dummy_inst);
        if (g_effect_num == CM_JUMP_LINE && g_param < RAD_TRACK_LINES) {
            riff->line = g_param;
            riff->track = rad_skip_to_line(riff->track_start, g_param, chan_riff);
        }
    }
}

static void rad_play_note(int channum, int8_t notenum, int8_t octave,
                          uint16_t instnum, uint8_t cmd, uint8_t param,
                          rad_source_t src, int op)
{
    rad_channel_t *chan = &g_channels[channum];
    rad_fx_t *fx = &chan->fx;
    uint8_t transposing = 0;

    if (g_entrances >= 8) return;
    g_entrances++;

    if (src == SRC_RIFF) fx = &chan->riff.fx;
    else if (src == SRC_IRIFF) fx = &chan->iriff.fx;

    if (cmd == CM_TONE_SLIDE) {
        if (notenum > 0 && notenum <= 12) {
            fx->tone_slide_oct = (uint8_t)octave;
            fx->tone_slide_freq = g_note_freq[notenum - 1];
        }
        goto tone_slide;
    }

    if (instnum > 0) {
        rad_instrument_t *oldinst = chan->instrument;
        rad_instrument_t *inst = &g_instruments[instnum - 1];
        chan->instrument = inst;

        if (inst->algorithm < 7) {
            /*
             * Skip the full instrument reload when the same instrument
             * is already active AND no instrument-riff was modifying
             * operator params.  The shadow-register check in RAD_SET_OPL3
             * would skip the actual I/O anyway, but this avoids ~1000
             * cycles of C computation (volume calc, array lookups) on 8088.
             */
            if (inst != oldinst || chan->iriff.speed_cnt)
                rad_load_instrument_opl3(channum);
            chan->key_flags |= (FLAG_KEY_OFF | FLAG_KEY_ON);

            RAD_RESET_FX(&chan->iriff.fx);

            if (src != SRC_IRIFF || inst != oldinst) {
                if (inst->riff && inst->riff_speed > 0) {
                    chan->iriff.track = chan->iriff.track_start = inst->riff;
                    chan->iriff.line = 0;
                    chan->iriff.speed = inst->riff_speed;
                    chan->iriff.last_instrument = 0;
                    chan->iriff.updated = 1;

                    if (notenum >= 1 && notenum <= 12) {
                        chan->iriff.transpose_oct = octave;
                        chan->iriff.transpose_note = notenum;
                        transposing = 1;
                    } else {
                        chan->iriff.transpose_oct = 3;
                        chan->iriff.transpose_note = 12;
                    }

                    chan->iriff.speed_cnt = 1;
                    rad_tick_riff(channum, &chan->iriff, 0);
                } else {
                    chan->iriff.speed_cnt = 0;
                }
            }
        } else {
            chan->instrument = NULL;
        }
    }

    if (cmd == CM_RIFF || cmd == CM_TRANSPOSE) {
        RAD_RESET_FX(&chan->riff.fx);
        {
            uint8_t p0 = RAD_DIV10(param);
            uint8_t p1 = RAD_MOD10(param);
            chan->riff.track = (p1 > 0) ? g_riffs[p0][p1 - 1] : NULL;
        }

        if (chan->riff.track) {
            chan->riff.track_start = chan->riff.track;
            chan->riff.line = 0;
            chan->riff.speed = g_speed;
            chan->riff.last_instrument = 0;
            chan->riff.updated = 1;

            if (cmd == CM_TRANSPOSE && notenum >= 1 && notenum <= 12) {
                chan->riff.transpose_oct = octave;
                chan->riff.transpose_note = notenum;
                transposing = 1;
            } else {
                chan->riff.transpose_oct = 3;
                chan->riff.transpose_note = 12;
            }

            chan->riff.speed_cnt = 1;
            rad_tick_riff(channum, &chan->riff, 1);
        } else {
            chan->riff.speed_cnt = 0;
        }
    }

    if (!transposing && notenum > 0) {
        if (notenum == 15) chan->key_flags |= FLAG_KEY_OFF;
        if (!chan->instrument || chan->instrument->algorithm < 7) {
            rad_play_note_opl3(channum, octave, notenum);
        }
    }

    if (!cmd) goto done;

    switch (cmd) {
    case CM_SET_VOL:
        rad_set_volume(channum, param);
        break;

    case CM_SET_SPEED:
        if (src == SRC_NONE) {
            g_speed = param;
            g_speed_cnt = param;
        } else if (src == SRC_RIFF) {
            chan->riff.speed = param;
            chan->riff.speed_cnt = param;
        } else if (src == SRC_IRIFF) {
            chan->iriff.speed = param;
            chan->iriff.speed_cnt = param;
        }
        break;

    case CM_PORTA_UP:
        fx->port_slide = (int8_t)param;
        break;

    case CM_PORTA_DN:
        fx->port_slide = (int8_t)(-((int8_t)param));
        break;

    case CM_TONE_VOL_SLIDE:
    case CM_VOL_SLIDE: {
        int8_t val = (int8_t)param;
        if (val >= 50) val = (int8_t)(-(val - 50));
        fx->vol_slide = val;
        if (cmd != CM_TONE_VOL_SLIDE) break;
    }
        /* fall through */
    case CM_TONE_SLIDE:
    tone_slide:
        {
            uint8_t speed = param;
            if (speed) fx->tone_slide_speed = speed;
            rad_get_slide_dir(channum, fx);
        }
        break;

    case CM_JUMP_LINE:
        if (param < RAD_TRACK_LINES && src == SRC_NONE) {
            g_line_jump = (int8_t)param;
        }
        break;

    case CM_MULTIPLIER:
        if (src == SRC_IRIFF) rad_load_inst_multiplier(channum, op, param);
        break;

    case CM_VOLUME:
        if (src == SRC_IRIFF) rad_load_inst_volume(channum, op, param);
        break;

    case CM_FEEDBACK:
        if (src == SRC_IRIFF) {
            uint8_t which = RAD_DIV10(param);
            uint8_t fb = RAD_MOD10(param);
            rad_load_inst_feedback(channum, which, fb);
        }
        break;
    }

done:
    g_entrances--;
}

static void rad_play_line(void)
{
    int i;
    uint8_t *trk = g_track;

    g_speed_cnt--;
    if (g_speed_cnt > 0) return;
    g_speed_cnt = g_speed;

    for (i = 0; i < RAD_CHANNELS; i++) {
        RAD_RESET_FX(&g_channels[i].fx);
    }

    g_line_jump = -1;

    if (trk && ((*trk & 0x7F) <= g_line)) {
        uint8_t lineid = *trk++;
        uint8_t last;
        do {
            int channum = *trk & 15;
            rad_channel_t *chan = &g_channels[channum];
            last = rad_unpack_note(&trk, &chan->last_instrument);
            rad_play_note(channum, g_note_num, g_octave_num, g_inst_num,
                          g_effect_num, g_param, SRC_NONE, 0);
        } while (!last);

        if (lineid & 0x80) trk = NULL;
        g_track = trk;
    }

    g_line++;
    if (g_line >= RAD_TRACK_LINES || g_line_jump >= 0) {
        if (g_line_jump >= 0) g_line = (uint8_t)g_line_jump;
        else g_line = 0;

        g_order++;
        g_track = rad_get_track();
        if (!g_track && !g_looping) {
            g_playing = 0;
            rad_silence_all();
            return;
        }
        if (g_line > 0) {
            g_track = rad_skip_to_line(g_track, g_line, 0);
        }
    }
}

/*
 * rad_update — called from the timer ISR at g_hertz Hz.
 *
 * Optimised: skip rad_tick_riff() entirely for inactive riffs (speed_cnt==0)
 * and skip rad_continue_fx() for channels with no active effects.
 * Typically only 2 of 18 riff slots and 3 of 27 effect slots are active,
 * so this avoids ~40 function calls per tick on 8086.
 */
static void rad_update(void)
{
    int i;
    rad_channel_t *chan;

    if (!g_playing || g_paused) return;

    /* Tick riffs — skip inactive ones (speed_cnt == 0 means dormant). */
    for (i = 0; i < RAD_CHANNELS; i++) {
        chan = &g_channels[i];
        if (chan->iriff.speed_cnt) rad_tick_riff(i, &chan->iriff, 0);
        if (chan->riff.speed_cnt)  rad_tick_riff(i, &chan->riff, 1);
    }

    rad_play_line();

    /* Continue effects — skip channels with all-zero effect state. */
    for (i = 0; i < RAD_CHANNELS; i++) {
        chan = &g_channels[i];
        if (RAD_HAS_FX(&chan->iriff.fx)) rad_continue_fx(i, &chan->iriff.fx);
        if (RAD_HAS_FX(&chan->riff.fx))  rad_continue_fx(i, &chan->riff.fx);
        if (RAD_HAS_FX(&chan->fx))       rad_continue_fx(i, &chan->fx);
    }

    g_play_time++;
}

static void rad_stop_state(void)
{
    uint16_t reg;
    int i;

    for (reg = 0x20; reg < 0xF6; reg++) {
        uint8_t val = (reg >= 0x60 && reg < 0xA0) ? 0xFF : 0;
        RAD_SET_OPL3(reg, val);
        if (g_use_opl3) RAD_SET_OPL3((uint16_t)(reg + 0x100), val);
    }

    RAD_SET_OPL3(1, 0x20);
    RAD_SET_OPL3(8, 0);
    RAD_SET_OPL3(0xBD, 0);
    if (g_use_opl3) {
        RAD_SET_OPL3(0x104, 0);
        RAD_SET_OPL3(0x105, 1);
    }

    g_speed_cnt = 1;
    g_order = 0;
    g_track = rad_get_track();
    g_line = 0;
    g_entrances = 0;
    g_master_vol = 64;

    for (i = 0; i < RAD_CHANNELS; i++) {
        rad_channel_t *chan = &g_channels[i];
        chan->last_instrument = 0;
        chan->instrument = NULL;
        chan->volume = 0;
        chan->detune_a = 0;
        chan->detune_b = 0;
        chan->key_flags = 0;
        chan->riff.speed_cnt = 0;
        chan->iriff.speed_cnt = 0;
    }
}

static int rad_parse_tune(uint8_t *tune, uint32_t size)
{
    uint8_t *s;
    uint8_t *end;

    if (size < 17) return RAD_ERR_BAD_FORMAT;
    if (memcmp(tune, "RAD by REALiTY!!", 16) != 0) return RAD_ERR_BAD_FORMAT;

    if (tune[0x10] != 0x10 && tune[0x10] != 0x21) return RAD_ERR_BAD_VERSION;

    g_version = tune[0x10] >> 4;
    g_use_opl3 = (uint8_t)((g_version >= 2) && (g_opl_type == OPL_TYPE_OPL3));

    s = tune + 0x11;
    end = tune + size;

    if (s >= end) return RAD_ERR_BAD_DATA;

    {
        uint8_t flags = *s++;
        g_speed = (uint8_t)(flags & 0x1F);
        if (g_speed == 0) g_speed = 6;
        g_pit_divisor = (uint16_t)(PIT_FREQ / 50UL);  /* 23863 */

        if (g_version >= 2 && (flags & 0x20)) {
            uint16_t bpm;
            if (s + 2 > end) return RAD_ERR_BAD_DATA;
            bpm = (uint16_t)(s[0] | ((uint16_t)s[1] << 8));
            if (bpm == 0) bpm = 1;
            g_pit_divisor = (uint16_t)((PIT_FREQ * 5UL) / ((uint32_t)bpm * 2UL));
            s += 2;
        }

        if (flags & 0x40) {
            g_pit_divisor = 0;  /* 0 = 65536 = BIOS 18.2 Hz rate */
        }

        g_description = NULL;
        if (g_version >= 2 || (flags & 0x80)) {
            g_description = s;
            while (s < end && *s) s++;
            if (s >= end) return RAD_ERR_BAD_DATA;
            s++;
        }
    }

    memset(g_instruments, 0, sizeof(g_instruments));
    g_num_instruments = 0;

    while (s < end) {
        uint8_t inst_num = *s++;
        if (inst_num == 0) break;
        if (inst_num > g_num_instruments) g_num_instruments = inst_num;

        {
            rad_instrument_t *inst = &g_instruments[inst_num - 1];
            if (g_version >= 2) {
                uint8_t name_len;
                int i;

                if (s >= end) return RAD_ERR_BAD_DATA;
                name_len = *s++;
                if (s + name_len > end) return RAD_ERR_BAD_DATA;
                s += name_len;  /* Skip instrument name (unused at runtime) */

                if (s >= end) return RAD_ERR_BAD_DATA;
                {
                    uint8_t alg = *s++;
                    inst->algorithm = (uint8_t)(alg & 7);
                    inst->panning[0] = (uint8_t)((alg >> 3) & 3);
                    inst->panning[1] = (uint8_t)((alg >> 5) & 3);

                    if (inst->algorithm < 7) {
                        uint8_t b;
                        if (s + 23 > end) return RAD_ERR_BAD_DATA;

                        b = *s++;
                        inst->feedback[0] = (uint8_t)(b & 15);
                        inst->feedback[1] = (uint8_t)(b >> 4);

                        b = *s++;
                        inst->detune = (uint8_t)(b >> 4);
                        inst->riff_speed = (uint8_t)(b & 15);

                        inst->volume = *s++;

                        for (i = 0; i < 4; i++) {
                            int j;
                            for (j = 0; j < 5; j++) {
                                inst->operators[i][j] = *s++;
                            }
                        }
                    } else {
                        if (s + 6 > end) return RAD_ERR_BAD_DATA;
                        s += 6;
                    }

                    if (alg & 0x80) {
                        if (s + 2 > end) return RAD_ERR_BAD_DATA;
                        {
                            uint16_t size_bytes = (uint16_t)(s[0] | (uint16_t)(s[1] << 8));
                            s += 2;
                            if (s + size_bytes > end) return RAD_ERR_BAD_DATA;
                            inst->riff = s;
                            s += size_bytes;
                        }
                    } else {
                        inst->riff = NULL;
                    }
                }
            } else {
                if (s + 11 > end) return RAD_ERR_BAD_DATA;
                inst->algorithm = (uint8_t)(s[8] & 1);
                inst->panning[0] = 0;
                inst->panning[1] = 0;
                inst->feedback[0] = (uint8_t)((s[8] >> 1) & 0x7);
                inst->feedback[1] = 0;
                inst->detune = 0;
                inst->riff_speed = 0;
                inst->volume = 64;

                inst->operators[0][0] = s[0];
                inst->operators[1][0] = s[1];
                inst->operators[2][0] = 0;
                inst->operators[3][0] = 0;
                inst->operators[0][1] = s[2];
                inst->operators[1][1] = s[3];
                inst->operators[2][1] = 0;
                inst->operators[3][1] = 0;
                inst->operators[0][2] = s[4];
                inst->operators[1][2] = s[5];
                inst->operators[2][2] = 0;
                inst->operators[3][2] = 0;
                inst->operators[0][3] = s[6];
                inst->operators[1][3] = s[7];
                inst->operators[2][3] = 0;
                inst->operators[3][3] = 0;
                inst->operators[0][4] = s[9];
                inst->operators[1][4] = s[10];
                inst->operators[2][4] = 0;
                inst->operators[3][4] = 0;
                inst->riff = NULL;

                s += 11;
            }
        }
    }

    if (s >= end) return RAD_ERR_BAD_DATA;
    g_order_list_size = *s++;
    g_order_list = s;
    if (s + g_order_list_size > end) return RAD_ERR_BAD_DATA;
    s += g_order_list_size;

    memset(g_tracks, 0, sizeof(g_tracks));
    g_num_tracks = 0;

    if (g_version >= 2) {
        while (s < end) {
            uint8_t track_num = *s++;
            if (track_num >= RAD_TRACKS) break;
            if (track_num + 1 > g_num_tracks) g_num_tracks = track_num + 1;
            if (s + 2 > end) return RAD_ERR_BAD_DATA;
            {
                uint16_t size_bytes = (uint16_t)(s[0] | (uint16_t)(s[1] << 8));
                s += 2;
                if (s + size_bytes > end) return RAD_ERR_BAD_DATA;
                g_tracks[track_num] = s;
                s += size_bytes;
            }
        }
    } else {
        int i;
        for (i = 0; i < 32; i++) {
            if (s + 2 > end) return RAD_ERR_BAD_DATA;
            {
                uint16_t pos = (uint16_t)(s[0] | (uint16_t)(s[1] << 8));
                s += 2;
                if (pos) {
                    g_num_tracks = i + 1;
                    if (pos >= size) return RAD_ERR_BAD_DATA;
                    g_tracks[i] = tune + pos;
                }
            }
        }
    }

    memset(g_riffs, 0, sizeof(g_riffs));
    if (g_version >= 2) {
        while (s < end) {
            uint8_t riffid = *s++;
            uint8_t riffnum = (uint8_t)(riffid >> 4);
            uint8_t channum = (uint8_t)(riffid & 15);
            if (riffnum >= RAD_RIFF_TRACKS || channum > RAD_CHANNELS) break;
            if (s + 2 > end) return RAD_ERR_BAD_DATA;
            {
                uint16_t size_bytes = (uint16_t)(s[0] | (uint16_t)(s[1] << 8));
                s += 2;
                if (s + size_bytes > end) return RAD_ERR_BAD_DATA;
                g_riffs[riffnum][channum - 1] = s;
                s += size_bytes;
            }
        }
    }

    memset(g_opl3_regs, 0xFF, sizeof(g_opl3_regs));
    rad_stop_state();

    return RAD_OK;
}

/*============================================================================
 * TIMER MANAGEMENT
 *============================================================================*/

static void rad_update_timer_rate(void)
{
    if (!g_playing || !g_old_timer_isr) return;

    if (g_pit_divisor == 0)
        g_pit_divisor = (uint16_t)(PIT_FREQ / 50UL);

    g_timer_divisor = g_pit_divisor;

    outp(PIT_CMD_PORT, 0x36);
    outp(PIT_CH0_PORT, g_pit_divisor & 0xFF);
    outp(PIT_CH0_PORT, (g_pit_divisor >> 8) & 0xFF);
}

static void __interrupt __far rad_timer_isr(void)
{
    rad_update();

    g_bios_tick_accum += g_timer_divisor;
    if (g_bios_tick_accum >= BIOS_TICK_RATE) {
        g_bios_tick_accum -= BIOS_TICK_RATE;
        _chain_intr(g_old_timer_isr);
    } else {
        outp(0x20, 0x20);
    }
}

/*============================================================================
 * PUBLIC API
 *============================================================================*/

int retro_rad_init(uint16_t opl_port)
{
    if (g_initialized) return RAD_ERR_ALREADY_INIT;

    if (opl_port == 0) opl_port = OPL_DEFAULT_PORT;
    g_opl_type = retro_opl_init(&g_opl, opl_port);
    if (g_opl_type == OPL_TYPE_NONE) return RAD_ERR_NO_OPL;

    retro_opl_write(&g_opl, OPL_REG_TEST, 0x20);
    if (g_opl_type == OPL_TYPE_OPL3) {
        retro_opl_set_opl3_mode(&g_opl, 1);
    }

    g_opl_port = opl_port;

    g_initialized = 1;
    g_paused = 0;
    g_loaded = 0;
    g_playing = 0;
    g_looping = 1;

    return RAD_OK;
}

void retro_rad_shutdown(void)
{
    if (!g_initialized) return;

    retro_rad_stop();
    retro_rad_unload();
    retro_opl_shutdown(&g_opl);

    g_initialized = 0;
}

int retro_rad_load_mem(const uint8_t *data, uint32_t size)
{
    uint8_t *copy;
    int err;

    if (!g_initialized) return RAD_ERR_NOT_INIT;
    if (size > RAD_MAX_FILE_SIZE) return RAD_ERR_NO_MEMORY;

    retro_rad_unload();

    copy = (uint8_t *)malloc(size + 1);
    if (!copy) return RAD_ERR_NO_MEMORY;

    memcpy(copy, data, size);
    copy[size] = 0;

    err = rad_parse_tune(copy, size + 1);
    if (err != RAD_OK) {
        free(copy);
        return err;
    }

    g_rad_data = copy;
    g_rad_size = size + 1;
    g_loaded = 1;
    return RAD_OK;
}

int retro_rad_load(const char *filename)
{
    FILE *fp;
    long size;
    uint8_t *data;
    int err;

    if (!g_initialized) return RAD_ERR_NOT_INIT;

    fp = fopen(filename, "rb");
    if (!fp) return RAD_ERR_FILE_NOT_FOUND;

    fseek(fp, 0, SEEK_END);
    size = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    if (size <= 0 || (uint32_t)size > RAD_MAX_FILE_SIZE) {
        fclose(fp);
        return RAD_ERR_BAD_FORMAT;
    }

    data = (uint8_t *)malloc((size_t)size + 1);
    if (!data) {
        fclose(fp);
        return RAD_ERR_NO_MEMORY;
    }

    if (fread(data, 1, (size_t)size, fp) != (size_t)size) {
        fclose(fp);
        free(data);
        return RAD_ERR_BAD_DATA;
    }

    fclose(fp);

    data[size] = 0;
    err = rad_parse_tune(data, (uint32_t)size + 1);
    if (err != RAD_OK) {
        free(data);
        return err;
    }

    g_rad_data = data;
    g_rad_size = (uint32_t)size + 1;
    g_loaded = 1;
    return RAD_OK;
}

void retro_rad_unload(void)
{
    if (g_playing) retro_rad_stop();
    if (g_rad_data) free(g_rad_data);
    g_rad_data = NULL;
    g_rad_size = 0;
    g_loaded = 0;
}

int retro_rad_play(void)
{
    if (!g_initialized) return RAD_ERR_NOT_INIT;
    if (!g_loaded) return RAD_ERR_NOT_LOADED;

    g_playing = 1;
    g_paused = 0;
    g_speed_cnt = 1;

    _disable();
    g_old_timer_isr = _dos_getvect(BIOS_TIMER_VEC);
    g_bios_tick_accum = 0;
    _dos_setvect(BIOS_TIMER_VEC, rad_timer_isr);
    _enable();

    rad_update_timer_rate();

    return RAD_OK;
}

void retro_rad_stop(void)
{
    if (!g_playing) return;

    g_playing = 0;

    if (g_old_timer_isr) {
        _disable();
        outp(PIT_CMD_PORT, 0x36);
        outp(PIT_CH0_PORT, 0x00);
        outp(PIT_CH0_PORT, 0x00);
        _dos_setvect(BIOS_TIMER_VEC, g_old_timer_isr);
        g_old_timer_isr = NULL;
        _enable();
    }

    rad_silence_all();
}

void retro_rad_set_paused(uint8_t paused)
{
    if (paused && !g_paused) {
        g_paused = 1;
        rad_silence_all();
    } else if (!paused && g_paused) {
        g_paused = 0;
    }
}

void retro_rad_set_looping(uint8_t loop)
{
    g_looping = loop ? 1 : 0;
}

void retro_rad_set_position(uint8_t order, uint8_t line)
{
    g_order = order;
    g_line = line;
    g_track = rad_get_track();
    if (g_track && g_line > 0) {
        g_track = rad_skip_to_line(g_track, g_line, 0);
    }
}

void retro_rad_tick(void)
{
    rad_update();
}

uint8_t retro_rad_is_playing(void)
{
    return g_playing;
}

uint8_t retro_rad_is_paused(void)
{
    return g_paused;
}

uint8_t retro_rad_is_loaded(void)
{
    return g_loaded;
}

uint8_t retro_rad_get_opl_type(void)
{
    return g_opl_type;
}

const char *retro_rad_get_description(void)
{
    return (const char *)g_description;
}

uint8_t retro_rad_get_speed(void)
{
    return g_speed;
}

uint8_t retro_rad_get_order(void)
{
    return g_order;
}

uint8_t retro_rad_get_order_count(void)
{
    return g_order_list_size;
}

uint8_t retro_rad_get_line(void)
{
    return g_line;
}

uint8_t retro_rad_get_pattern(void)
{
    if (!g_order_list || g_order >= g_order_list_size) return 0;
    return (uint8_t)(g_order_list[g_order] & 0x7F);
}

uint16_t retro_rad_get_hertz(void)
{
    if (g_pit_divisor == 0) return 18;
    return (uint16_t)(PIT_FREQ / (uint32_t)g_pit_divisor);
}

void retro_rad_set_volume(uint8_t volume)
{
    int i;

    if (volume > 64) volume = 64;
    g_master_vol = volume;

    for (i = 0; i < RAD_CHANNELS; i++) {
        rad_set_volume(i, g_channels[i].volume);
    }
}

uint8_t retro_rad_get_volume(void)
{
    return g_master_vol;
}
