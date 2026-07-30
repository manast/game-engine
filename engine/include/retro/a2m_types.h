/*
 * Retro Game Engine - Adlib Tracker II Data Types
 *
 * Data structures for the A2M file format and AT2 player state.
 * Clean-room implementation based on format documentation.
 *
 * A2M Format Overview:
 *   - Magic: "_A2module_" (10 bytes)
 *   - Versions 1-14, with different compression per version:
 *     v1: SIXPACK, v2: LZW, v3: LZSS, v4: uncompressed
 *     v5-8: same as v1-4 but 18 channels
 *     v9-11: APACK compression
 *     v12-14: LZH compression (current/recommended)
 *   - Song data: instruments, macros, pattern order, flags
 *   - Pattern data: up to 128 patterns, 8 per block, 16 blocks max
 *
 * Pattern Cell:
 *   6 bytes: note, instrument, effect1_type, effect1_data,
 *            effect2_type, effect2_data
 */
#ifndef RETRO_A2M_TYPES_H
#define RETRO_A2M_TYPES_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * FORMAT CONSTANTS
 *============================================================================*/

#define A2M_MAGIC           "_A2module_"
#define A2M_MAGIC_LEN       10

/* Current file format version */
#define A2M_FFVER_CURRENT   14
#define A2M_FFVER_MIN       1
#define A2M_FFVER_MAX       14

/* Limits */
#define A2M_MAX_INSTRUMENTS 255
#define A2M_MAX_PATTERNS    128
#define A2M_MAX_ORDER       128
#define A2M_MAX_TRACKS      20
#define A2M_MAX_ROWS        256     /* Configurable pattern length */
#define A2M_ROWS_DEFAULT    64

/* Number of macros */
#define A2M_MAX_MACROS      255

/* Pattern data organization: up to 16 blocks of 8 patterns each */
#define A2M_PATTERNS_PER_BLOCK  8
#define A2M_MAX_BLOCKS          16

/*============================================================================
 * NOTE VALUES
 *============================================================================*/

#define A2M_NOTE_NONE       0       /* No note */
#define A2M_NOTE_MIN        1       /* C-1 */
#define A2M_NOTE_MAX        97      /* B-8+1 */
#define A2M_NOTE_KEYOFF     0xFF    /* Key-off marker */

/* Note = octave * 12 + semitone + 1 */
/* C-1=1, C#1=2, D-1=3, ... B-1=12, C-2=13, ... */

/*============================================================================
 * EFFECT COMMANDS
 *============================================================================*/

/* First-column effects (ef_ prefix) */
#define EF_ARPEGGIO             0x00
#define EF_FSLIDE_UP            0x01
#define EF_FSLIDE_DOWN          0x02
#define EF_TONE_PORTAMENTO      0x03
#define EF_VIBRATO              0x04
#define EF_TPORTA_VOLSLIDE      0x05
#define EF_VIBRATO_VOLSLIDE     0x06
#define EF_TREMOLO              0x07
#define EF_SET_PANNING          0x08
#define EF_SET_SPEED            0x09
#define EF_VOL_SLIDE            0x0A
#define EF_POSITION_JUMP        0x0B
#define EF_SET_INS_VOLUME       0x0C
#define EF_PATTERN_BREAK        0x0D
#define EF_EXTENDED             0x0E
#define EF_SET_TEMPO            0x0F
#define EF_SET_GLOBAL_VOLUME    0x10
#define EF_GLOBAL_VOL_SLIDE     0x11
#define EF_FSLIDE_UP_FINE       0x12
#define EF_FSLIDE_DOWN_FINE     0x13
#define EF_SET_CARRIER_VOL      0x14
#define EF_SET_MODULATOR_VOL    0x15
#define EF_SET_WAVEFORM         0x16
#define EF_RETRIG_NOTE          0x17
#define EF_TREMOR               0x18
#define EF_EXTENDED2            0x19
#define EF_EXTRA_FINE_VIBRATO   0x1B
#define EF_EXTENDED3            0x1D
#define EF_MULTI_RETRIG         0x1E
#define EF_FORCE_INS_VOLUME     0x1F

/* Extended commands (EF_EXTENDED sub-commands, high nibble) */
#define EF_EX_SET_TREM_DEPTH    0x0
#define EF_EX_SET_VIB_DEPTH     0x1
#define EF_EX_SET_ATTACK_M      0x2
#define EF_EX_SET_DECAY_M       0x3
#define EF_EX_SET_SUSTAIN_M     0x4
#define EF_EX_SET_RELEASE_M     0x5
#define EF_EX_SET_ATTACK_C      0x6
#define EF_EX_SET_DECAY_C       0x7
#define EF_EX_SET_SUSTAIN_C     0x8
#define EF_EX_SET_RELEASE_C     0x9
#define EF_EX_SET_FEEDBACK       0xA
#define EF_EX_SET_PANNING_POS   0xB
#define EF_EX_PATTERN_LOOP      0xC
#define EF_EX_PATTERN_DELAY     0xD
#define EF_EX_EXTENDED_CMD2     0xF

/* Extended2 commands (EF_EXTENDED2 sub-commands, high nibble) */
#define EF_EX2_FINE_TUNE_UP     0x1
#define EF_EX2_FINE_TUNE_DOWN   0x2
#define EF_EX2_NOTE_CUT         0x3
#define EF_EX2_NOTE_DELAY       0x4
#define EF_EX2_PAT_DELAY_ROW    0x8
#define EF_EX2_VOL_SLIDE_UP_XF  0x5
#define EF_EX2_VOL_SLIDE_DN_XF  0x6

/* Extended3 commands (EF_EXTENDED3 sub-commands, high nibble) */
#define EF_EX3_SET_MULTIP_M     0x0
#define EF_EX3_SET_MULTIP_C     0x1
#define EF_EX3_SET_KSL_M        0x4
#define EF_EX3_SET_KSL_C        0x5
#define EF_EX3_SET_TREMOLO_M    0x6
#define EF_EX3_SET_TREMOLO_C    0x7
#define EF_EX3_SET_VIBRATO_M    0x8
#define EF_EX3_SET_VIBRATO_C    0x9
#define EF_EX3_SET_KSR_M        0xA
#define EF_EX3_SET_KSR_C        0xB
#define EF_EX3_SET_SUSTAIN_M    0xC
#define EF_EX3_SET_SUSTAIN_C    0xD

/* Extended command 2 sub-commands (ef_ex_cmd2 values, low nibble) */
#define EF_EX_CMD2_RESET_VOL    0x0
#define EF_EX_CMD2_LOCK_VOL     0x1
#define EF_EX_CMD2_UNLOCK_VOL   0x2
#define EF_EX_CMD2_LOCK_VP      0x3
#define EF_EX_CMD2_UNLOCK_VP    0x4
#define EF_EX_CMD2_VIB_OFF      0x5
#define EF_EX_CMD2_TREM_OFF     0x6
#define EF_EX_CMD2_VSLIDE_CAR   0x7
#define EF_EX_CMD2_VSLIDE_MOD   0x8
#define EF_EX_CMD2_VSLIDE_DEF   0x9
#define EF_EX_CMD2_RSS          0xA

/*============================================================================
 * FM INSTRUMENT DATA
 *============================================================================*/

/* Raw FM register data for one instrument (11 bytes) */
typedef struct {
    uint8_t am_vib_eg_mod;      /* Modulator: AM/Vib/EG/KSR/Multiplier */
    uint8_t am_vib_eg_car;      /* Carrier: AM/Vib/EG/KSR/Multiplier */
    uint8_t ksl_volume_mod;     /* Modulator: Key Scale Level / Volume */
    uint8_t ksl_volume_car;     /* Carrier: Key Scale Level / Volume */
    uint8_t attack_decay_mod;   /* Modulator: Attack Rate / Decay Rate */
    uint8_t attack_decay_car;   /* Carrier: Attack Rate / Decay Rate */
    uint8_t sustain_release_mod;/* Modulator: Sustain Level / Release Rate */
    uint8_t sustain_release_car;/* Carrier: Sustain Level / Release Rate */
    uint8_t waveform_mod;       /* Modulator: Waveform Select */
    uint8_t waveform_car;       /* Carrier: Waveform Select */
    uint8_t feedback_fm;        /* Feedback / FM-AM connection */
} a2m_fm_data_t;

/* AT2 instrument (includes FM data + metadata) */
typedef struct {
    a2m_fm_data_t fm_data;      /* 11 bytes of FM register data */
    uint8_t panning;            /* 0=center, 1=left, 2=right */
    int8_t  fine_tune;          /* Fine tuning adjustment */
    uint8_t perc_voice;         /* Percussion voice type (0=normal) */
} a2m_instrument_t;

/*============================================================================
 * PATTERN DATA
 *============================================================================*/

/*
 * One pattern cell (6 bytes) - represents one channel at one row.
 */
typedef struct {
    uint8_t note;               /* Note value (0=none, 1-97=note, 0xFF=key-off) */
    uint8_t instr_def;          /* Instrument number (0=no change) */
    uint8_t effect_def;         /* Effect 1 command */
    uint8_t effect;             /* Effect 1 parameter */
    uint8_t effect_def2;        /* Effect 2 command */
    uint8_t effect2;            /* Effect 2 parameter */
} a2m_chunk_t;

/*============================================================================
 * MACRO DATA
 *============================================================================*/

/*
 * FM Register Macro Table Entry
 * Controls real-time modification of FM parameters.
 */
typedef struct {
    uint8_t length;             /* Macro length (0 = unused) */
    uint8_t loop_begin;         /* Loop start position */
    uint8_t loop_length;        /* Loop length (0 = no loop) */
    uint8_t keyoff_pos;         /* Key-off jump position */
    uint8_t data[255];          /* Macro data bytes */
} a2m_fm_macro_t;

/*
 * Arpeggio Macro Table Entry
 * Cycles through note offsets for chiptune arpeggios.
 */
typedef struct {
    uint8_t length;
    uint8_t loop_begin;
    uint8_t loop_length;
    uint8_t keyoff_pos;
    uint8_t data[255];          /* Note offset values */
} a2m_arp_macro_t;

/*
 * Vibrato Macro Table Entry
 * Controls frequency modulation patterns.
 */
typedef struct {
    uint8_t length;
    uint8_t loop_begin;
    uint8_t loop_length;
    uint8_t keyoff_pos;
    int8_t  data[255];          /* Frequency offset values (signed) */
} a2m_vib_macro_t;

/*
 * Instrument Macro Assignment
 * Links an instrument to its macro tables.
 */
typedef struct {
    uint8_t fm_macro;           /* FM register macro index (0=none) */
    uint8_t arp_macro;          /* Arpeggio macro index (0=none) */
    uint8_t vib_macro;          /* Vibrato macro index (0=none) */
    uint8_t fm_macro_speed;     /* FM macro playback speed */
    uint8_t arp_macro_speed;    /* Arpeggio macro speed */
    uint8_t vib_macro_speed;    /* Vibrato macro speed */
} a2m_instr_macro_t;

/*============================================================================
 * SONG DATA STRUCTURE
 *============================================================================*/

/*
 * Compact song data - player-side structure for A2M files.
 *
 * NOTE: This is NOT a binary-compatible copy of Pascal's tFIXED_SONGDATA.
 * The Pascal struct is ~1.1MB (contains full macro tables, pattern names,
 * etc.). This compact struct stores only what the player needs (~16KB).
 * The loader extracts fields from known byte offsets during decompression.
 *
 * Pascal tFIXED_SONGDATA field order and byte offsets:
 *   0:        songname          String[42]              43 bytes
 *   43:       composer          String[42]              43 bytes
 *   86:       instr_names       [1..255] of String[42]  10965 bytes
 *   11051:    instr_data        [1..255] of tADTRACK2_INS  3570 bytes
 *   14621:    instr_macros      [1..255] of tREGISTER_TABLE  976905 bytes
 *   991526:   macro_table       tARP_VIB_MACRO_TABLE    132855 bytes
 *   1124381:  pattern_order     [0..$7F] of Byte        128 bytes
 *   1124509:  tempo             Byte                    1 byte
 *   1124510:  speed             Byte                    1 byte
 *   1124511:  common_flag       Byte                    1 byte
 *   1124512:  patt_len          Word                    2 bytes
 *   1124514:  nm_tracks         Byte                    1 byte
 *   1124515:  macro_speedup     Word                    2 bytes
 *   1124517:  flag_4op          Byte                    1 byte
 *   1124518:  lock_flags        [1..20] of Byte         20 bytes
 *   1124538:  pattern_names     (not loaded)
 *   1130042:  dis_fmreg_col     (not loaded)
 *   Total v11: 1137182 bytes;  v12+: adds ins_4op_flags, reserved, bpm
 */
typedef struct {
    char    songname[43];       /* Song name (Pascal String[42]: len + 42 chars) */
    char    composer[43];       /* Composer name */

    /* Instrument names BEFORE instrument data (matches Pascal order) */
    char    instr_names[A2M_MAX_INSTRUMENTS][43];

    /* Instrument register data */
    a2m_instrument_t instr_data[A2M_MAX_INSTRUMENTS];

    /* Macro assignments (compact: 6 bytes each, NOT the full Pascal
     * tREGISTER_TABLE of 3831 bytes each - macros not yet supported) */
    a2m_instr_macro_t instr_macros[A2M_MAX_INSTRUMENTS];

    /* Pattern order table */
    uint8_t pattern_order[A2M_MAX_ORDER];

    /* Playback settings */
    uint8_t tempo;              /* Tempo (BPM / 2.5, controls IRQ rate) */
    uint8_t speed;              /* Speed (ticks per row) */

    /* Flags */
    uint8_t common_flag;        /* Bit flags for various settings */
    uint16_t patt_len;          /* Pattern length (rows per pattern) */
    uint8_t nm_tracks;          /* Number of active tracks (channels) */
    uint16_t macro_speedup;     /* Macro speed multiplier */

    /* OPL3 flags */
    uint8_t flag_4op;           /* 4-operator channel enable bits */
    uint8_t lock_flags[A2M_MAX_TRACKS]; /* Per-channel lock/pan flags */
} a2m_songdata_t;

/*============================================================================
 * FILE HEADER STRUCTURES
 *============================================================================*/

/*
 * A2M file header for versions 12-14 (modern format, LZH compression).
 */
#pragma pack(push, 1)
typedef struct {
    char     ident[10];         /* "_A2module_" */
    uint32_t crc32;             /* CRC-32 of compressed data */
    uint8_t  ffver;             /* File format version (12-14) */
    uint8_t  patts;             /* Number of patterns */
    uint32_t b0len;             /* Compressed size of song data block */
    uint32_t b1len[16];         /* Compressed sizes of pattern blocks */
} a2m_header_t;

/*
 * Old A2M header for versions 1-8 (legacy format).
 */
typedef struct {
    char     ident[10];         /* "_A2module_" */
    uint32_t crc32;             /* CRC-32 */
    uint8_t  ffver;             /* File format version (1-8) */
    uint8_t  patts;             /* Number of patterns */
    uint16_t b0len;             /* Block 0 compressed size */
    uint16_t b1len;             /* Block 1 compressed size */
    uint16_t b2len;             /* Block 2 compressed size */
    uint16_t b3len;             /* Block 3 compressed size */
    uint16_t b4len;             /* Block 4 compressed size */
    uint16_t b5len;             /* Block 5 compressed size */
    uint16_t b6len;             /* Block 6 compressed size */
    uint16_t b7len;             /* Block 7 compressed size */
    uint16_t b8len;             /* Block 8 compressed size */
} a2m_old_header_t;
#pragma pack(pop)

/*============================================================================
 * PLAYER STATE
 *============================================================================*/

/*
 * Per-channel player state.
 * Tracks all the real-time playback state for one OPL channel.
 */
typedef struct {
    /* FM parameter state */
    a2m_fm_data_t   fmpar;          /* Current FM register values */
    uint8_t         panning;        /* Current panning */

    /* Volume state */
    uint8_t         volume;         /* Channel volume (0-63) */
    uint8_t         carrier_vol;    /* Carrier output level */
    uint8_t         modulator_vol;  /* Modulator output level */

    /* Frequency state */
    uint16_t        freq;           /* Current frequency (F-number + block) */
    uint8_t         note;           /* Current note number */
    uint8_t         octave;         /* Current octave */

    /* Effect state */
    uint8_t         effect_def;     /* Current effect 1 command */
    uint8_t         effect;         /* Current effect 1 parameter */
    uint8_t         effect_def2;    /* Current effect 2 command */
    uint8_t         effect2;        /* Current effect 2 parameter */

    /* Portamento */
    uint16_t        porta_target;   /* Tone portamento target freq */
    uint8_t         porta_speed;    /* Tone portamento speed */

    /* Vibrato */
    uint8_t         vib_speed;      /* Vibrato speed */
    uint8_t         vib_depth;      /* Vibrato depth */
    uint8_t         vib_pos;        /* Vibrato table position */

    /* Tremolo */
    uint8_t         trem_speed;     /* Tremolo speed */
    uint8_t         trem_depth;     /* Tremolo depth */
    uint8_t         trem_pos;       /* Tremolo table position */

    /* Arpeggio */
    uint8_t         arp_data;       /* Arpeggio parameter (x*16+y) */
    uint8_t         arp_pos;        /* Current arpeggio position (0-2) */

    /* Retrig */
    uint8_t         retrig_count;   /* Retrig tick counter */
    uint8_t         retrig_speed;   /* Retrig speed */

    /* Tremor */
    uint8_t         tremor_data;    /* Tremor parameter (on*16+off) */
    uint8_t         tremor_pos;     /* Tremor position */
    uint8_t         tremor_on;      /* Is tremor in "on" phase? */

    /* Frequency slide memory */
    uint8_t         fslide_up;      /* Last freq slide up value */
    uint8_t         fslide_down;    /* Last freq slide down value */
    uint8_t         fslide_up_fine; /* Last fine slide up value */
    uint8_t         fslide_dn_fine; /* Last fine slide down value */

    /* Volume slide memory */
    uint8_t         vol_slide;      /* Last volume slide value */

    /* Flags */
    uint8_t         instrument;     /* Current instrument number */
    uint8_t         key_on;         /* Is key currently on? */
    uint8_t         was_visible;    /* Was channel active? */

    /* Pattern loop state */
    uint8_t         ploop_row;      /* Pattern loop start row */
    uint8_t         ploop_count;    /* Pattern loop remaining iterations */

    /* Macro state */
    uint8_t         fm_macro_pos;   /* FM macro current position */
    uint8_t         arp_macro_pos;  /* Arpeggio macro position */
    uint8_t         vib_macro_pos;  /* Vibrato macro position */
    uint8_t         fm_macro_tick;  /* FM macro tick counter */
    uint8_t         arp_macro_tick; /* Arpeggio macro tick counter */
    uint8_t         vib_macro_tick; /* Vibrato macro tick counter */
    uint8_t         key_off_flag;   /* Note has been keyed off */

    /* Lock flags */
    uint8_t         vol_locked;     /* Volume is locked */
    uint8_t         vp_locked;      /* Volume/panning locked */
} a2m_channel_state_t;

/*
 * Global player state.
 */
typedef struct {
    /* Song data (loaded from file) */
    a2m_songdata_t  *songdata;      /* Song header + instruments */
    a2m_chunk_t     *patterns[A2M_MAX_BLOCKS]; /* Pattern data blocks */

    /* Playback position */
    uint8_t         current_order;  /* Position in pattern order table */
    uint8_t         current_pattern;/* Currently playing pattern number */
    uint8_t         current_row;    /* Current row in pattern */
    uint8_t         next_row;       /* Next row to play (for pattern break) */
    uint8_t         next_order;     /* Next order to jump to */
    uint8_t         do_position_jump; /* Flag: position jump pending */
    uint8_t         do_pattern_break; /* Flag: pattern break pending */

    /* Timing */
    uint8_t         speed;          /* Ticks per row */
    uint8_t         tempo;          /* Timer rate (IRQ frequency) */
    uint8_t         tick;           /* Current tick within row */

    /* Channel states */
    a2m_channel_state_t channels[A2M_MAX_TRACKS];

    /* Global state */
    uint8_t         global_volume;  /* Global volume (0-63) */
    uint8_t         playing;        /* Is playback active? */
    uint8_t         looping;        /* Loop when song ends? */
    uint8_t         pattern_delay;  /* Pattern delay counter */

    /* Configuration */
    uint8_t         num_tracks;     /* Active channels (from songdata) */
    uint16_t        patt_len;       /* Rows per pattern */
    uint8_t         flag_4op;       /* 4-operator channel config */
    uint16_t        macro_speedup;  /* Macro speed multiplier */

    /* IRQ state */
    uint16_t        irq_freq;       /* Current IRQ frequency in Hz */
    uint16_t        tick_counter;   /* Sub-tick accumulator */
    uint16_t        macro_tick_counter; /* Macro sub-tick accumulator */
} a2m_player_state_t;

/*============================================================================
 * FREQUENCY TABLE
 *============================================================================*/

/*
 * OPL F-Number table for one octave (C through B).
 * These are the base F-numbers for octave 0.
 * For higher octaves, use the Block field (bits 2-4 of reg Bx).
 *
 * F-numbers from AT2: $157,$16b,$181,$198,$1b0,$1ca,$1e5,$202,$220,$241,$263,$287
 */
#define A2M_FNUM_C      0x157
#define A2M_FNUM_CS     0x16B
#define A2M_FNUM_D      0x181
#define A2M_FNUM_DS     0x198
#define A2M_FNUM_E      0x1B0
#define A2M_FNUM_F      0x1CA
#define A2M_FNUM_FS     0x1E5
#define A2M_FNUM_G      0x202
#define A2M_FNUM_GS     0x220
#define A2M_FNUM_A      0x241
#define A2M_FNUM_AS     0x263
#define A2M_FNUM_B      0x287

#ifdef __cplusplus
}
#endif

#endif /* RETRO_A2M_TYPES_H */
