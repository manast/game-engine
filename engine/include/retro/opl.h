/*
 * Retro Game Engine - OPL2/OPL3 Hardware Driver
 *
 * Low-level driver for Yamaha YMF262 (OPL3) / YM3812 (OPL2) FM synthesis.
 * Provides register-level access with write caching and proper I/O delays.
 *
 * OPL2: 9 melody channels (2-operator) or 6 melody + 5 percussion
 * OPL3: 18 melody channels (2-operator) or 6x 4-operator + 6x 2-operator
 *
 * Port Addresses:
 *   0x388 - OPL2/OPL3 primary index register
 *   0x389 - OPL2/OPL3 primary data register
 *   0x38A - OPL3 secondary index register
 *   0x38B - OPL3 secondary data register
 *
 * Usage:
 *   #include <retro/opl.h>
 *
 *   retro_opl_t opl;
 *   retro_opl_init(&opl, 0x388);   // Auto-detect OPL2/OPL3
 *   retro_opl_write(&opl, 0x20, 0x21);  // Set modulator params ch1
 *   retro_opl_shutdown(&opl);
 */
#ifndef RETRO_OPL_H
#define RETRO_OPL_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * CONSTANTS
 *============================================================================*/

/* Default OPL port base address */
#define OPL_DEFAULT_PORT    0x388

/* OPL chip types */
#define OPL_TYPE_NONE       0
#define OPL_TYPE_OPL2       2   /* YM3812 - 9 channels, 2-op */
#define OPL_TYPE_OPL3       3   /* YMF262 - 18 channels, 2/4-op */

/* Number of registers per bank */
#define OPL_NUM_REGS        256

/* OPL3 has two register banks */
#define OPL_NUM_BANKS       2

/* OPL channel counts */
#define OPL2_NUM_CHANNELS   9
#define OPL3_NUM_CHANNELS   18

/* Maximum number of 4-op channel pairs */
#define OPL3_MAX_4OP_PAIRS  6

/*============================================================================
 * OPL REGISTER OFFSETS
 *============================================================================*/

/* Global registers */
#define OPL_REG_TEST            0x01    /* Test / Waveform select enable */
#define OPL_REG_TIMER1          0x02    /* Timer 1 count */
#define OPL_REG_TIMER2          0x03    /* Timer 2 count */
#define OPL_REG_TIMER_CTRL      0x04    /* Timer control / IRQ flags */
#define OPL_REG_CONNECTION_SEL  0x04    /* OPL3 bank 1: 4-op connection sel */
#define OPL_REG_OPL3_ENABLE     0x05    /* OPL3 mode enable (bank 1) */
#define OPL_REG_CSW_NOTESEL     0x08    /* CSW / Note-Select */
#define OPL_REG_RHYTHM          0xBD    /* Percussion mode / vibrato depth */

/* Per-operator registers (add operator offset) */
#define OPL_REG_AM_VIB_EG      0x20    /* AM/Vibrato/EG type/KSR/Mult */
#define OPL_REG_KSL_VOLUME     0x40    /* Key Scale Level / Output Level */
#define OPL_REG_ATTACK_DECAY   0x60    /* Attack Rate / Decay Rate */
#define OPL_REG_SUSTAIN_RELEASE 0x80   /* Sustain Level / Release Rate */
#define OPL_REG_WAVEFORM       0xE0    /* Waveform Select */

/* Per-channel registers (add channel offset) */
#define OPL_REG_FNUM_LO        0xA0    /* Frequency Number (low 8 bits) */
#define OPL_REG_KEYON_BLOCK     0xB0    /* Key-On / Block / F-Number high */
#define OPL_REG_FEEDBACK_CON    0xC0    /* Feedback / Connection / Panning */

/*============================================================================
 * OPERATOR OFFSET TABLES
 *============================================================================*/

/*
 * OPL operator offset from channel number.
 * OPL channels 0-8 use operators at these register offsets:
 *
 *   Channel:    0  1  2  3  4  5  6  7  8
 *   Modulator:  0  1  2  8  9  A 10 11 12
 *   Carrier:    3  4  5  B  C  D 13 14 15
 *
 * For OPL3 channels 9-17, add 0x100 to select bank 1, same offsets.
 */

/*============================================================================
 * OPL STATE STRUCTURE
 *============================================================================*/

typedef struct {
    uint16_t    port_base;          /* Base I/O port (usually 0x388) */
    uint8_t     chip_type;          /* OPL_TYPE_NONE / OPL2 / OPL3 */
    uint8_t     reg_cache[OPL_NUM_BANKS][OPL_NUM_REGS]; /* Register cache */
} retro_opl_t;

/*============================================================================
 * API FUNCTIONS
 *============================================================================*/

/**
 * Initialize OPL driver and detect chip type.
 *
 * @param opl       OPL state structure (caller-allocated)
 * @param port_base I/O port base address (0x388 for standard, 0 for auto)
 * @return          OPL_TYPE_OPL2, OPL_TYPE_OPL3, or OPL_TYPE_NONE
 */
uint8_t retro_opl_init(retro_opl_t *opl, uint16_t port_base);

/**
 * Shut down OPL: silence all channels, disable OPL3 mode.
 *
 * @param opl       OPL state structure
 */
void retro_opl_shutdown(retro_opl_t *opl);

/**
 * Write a value to an OPL register (bank 0).
 * Skips the write if the cached value matches (write coalescing).
 *
 * @param opl       OPL state structure
 * @param reg       Register index (0x00-0xFF)
 * @param val       Value to write
 */
void retro_opl_write(retro_opl_t *opl, uint8_t reg, uint8_t val);

/**
 * Write a value to an OPL register, bypassing the cache.
 * Use for registers where caching is unsafe (e.g., timer, status).
 *
 * @param opl       OPL state structure
 * @param reg       Register index
 * @param val       Value to write
 */
void retro_opl_write_direct(retro_opl_t *opl, uint8_t reg, uint8_t val);

/**
 * Write a value to an OPL3 secondary register bank (bank 1).
 * Only valid on OPL3 chips (channels 9-17).
 *
 * @param opl       OPL state structure
 * @param reg       Register index (0x00-0xFF)
 * @param val       Value to write
 */
void retro_opl_write_secondary(retro_opl_t *opl, uint8_t reg, uint8_t val);

/**
 * Read cached register value.
 *
 * @param opl       OPL state structure
 * @param bank      Bank number (0 or 1)
 * @param reg       Register index
 * @return          Cached value
 */
uint8_t retro_opl_read_cache(const retro_opl_t *opl, uint8_t bank, uint8_t reg);

/**
 * Reset all OPL registers to zero (silence).
 *
 * @param opl       OPL state structure
 */
void retro_opl_reset(retro_opl_t *opl);

/**
 * Get the operator register offset for a given channel.
 *
 * @param channel   OPL channel (0-8 for OPL2, 0-17 for OPL3)
 * @param is_carrier 0 for modulator, 1 for carrier
 * @return          Register offset to add to base register (e.g., 0x20)
 */
uint8_t retro_opl_op_offset(uint8_t channel, uint8_t is_carrier);

/**
 * Enable or disable OPL3 mode.
 * When disabled, only OPL2-compatible registers are active.
 *
 * @param opl       OPL state structure
 * @param enable    1 to enable OPL3, 0 to disable
 */
void retro_opl_set_opl3_mode(retro_opl_t *opl, uint8_t enable);

/**
 * Key-on: trigger a note on the specified channel.
 *
 * @param opl       OPL state structure
 * @param channel   Channel number (0-8 or 0-17)
 */
void retro_opl_key_on(retro_opl_t *opl, uint8_t channel);

/**
 * Key-off: release a note on the specified channel.
 *
 * @param opl       OPL state structure
 * @param channel   Channel number (0-8 or 0-17)
 */
void retro_opl_key_off(retro_opl_t *opl, uint8_t channel);

/**
 * Set frequency for a channel.
 *
 * @param opl       OPL state structure
 * @param channel   Channel number (0-8 or 0-17)
 * @param fnum      F-Number (10 bits, 0-1023)
 * @param block     Octave block (0-7)
 */
void retro_opl_set_frequency(retro_opl_t *opl, uint8_t channel,
                             uint16_t fnum, uint8_t block);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_OPL_H */
