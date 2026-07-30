/*
 * Retro Game Engine - OPL2/OPL3 Hardware Driver Implementation
 *
 * Clean-room implementation of OPL FM synthesis chip driver.
 * Provides detection, register I/O with caching, and helper functions.
 *
 * OPL2 (YM3812): 9 channels, 2 operators per channel
 * OPL3 (YMF262): 18 channels, 2 or 4 operators per channel
 *
 * I/O Timing Requirements:
 *   OPL2: Wait 3.3 microseconds after index write (6 I/O reads)
 *          Wait 23 microseconds after data write (35 I/O reads)
 *   OPL3: Wait 0.1 microseconds after any write
 *          (but in practice we do a few I/O reads for safety)
 */

#include <retro/opl.h>
#include <conio.h>      /* inp() / outp() for DOS port I/O */
#include <string.h>     /* memset() */

/*============================================================================
 * OPERATOR OFFSET LOOKUP TABLES
 *============================================================================*/

/*
 * Operator offsets within a bank (register offset from channel base).
 * Each OPL channel has a modulator (slot 1) and carrier (slot 2).
 * The operator register addresses are NOT contiguous per channel.
 *
 * Channels 0-2:  operators at offsets 0x00-0x02 (mod) and 0x03-0x05 (car)
 * Channels 3-5:  operators at offsets 0x08-0x0A (mod) and 0x0B-0x0D (car)
 * Channels 6-8:  operators at offsets 0x10-0x12 (mod) and 0x13-0x15 (car)
 */
static const uint8_t op_mod_offset[9] = {
    0x00, 0x01, 0x02, 0x08, 0x09, 0x0A, 0x10, 0x11, 0x12
};

static const uint8_t op_car_offset[9] = {
    0x03, 0x04, 0x05, 0x0B, 0x0C, 0x0D, 0x13, 0x14, 0x15
};

/*============================================================================
 * INTERNAL I/O HELPERS
 *============================================================================*/

/*
 * Delay by reading the status port.
 * Each I/O read takes ~1 microsecond on ISA bus.
 */
static void opl_delay_short(uint16_t port)
{
    /* OPL3 needs minimal delay (~0.1us), but we do 4 reads for safety */
    (void)inp(port);
    (void)inp(port);
    (void)inp(port);
    (void)inp(port);
}

static void opl_delay_long(uint16_t port)
{
    /* OPL2 needs 23us after data write = ~35 I/O reads at ~0.66us each */
    uint8_t i;
    for (i = 0; i < 36; i++) {
        (void)inp(port);
    }
}

/*
 * Raw register write to bank 0 (primary port pair).
 */
static void opl_raw_write(uint16_t port, uint8_t reg, uint8_t val)
{
    outp(port, reg);        /* Select register */
    opl_delay_short(port);  /* Wait for index latch */
    outp(port + 1, val);    /* Write data */
    opl_delay_long(port);   /* Wait for data latch (OPL2 timing) */
}

/*
 * Raw register write to bank 1 (secondary port pair, OPL3 only).
 */
static void opl_raw_write_secondary(uint16_t port, uint8_t reg, uint8_t val)
{
    outp(port + 2, reg);    /* Select register on secondary port */
    opl_delay_short(port);  /* Wait for index latch */
    outp(port + 3, val);    /* Write data on secondary port */
    opl_delay_short(port);  /* OPL3 only needs short delay */
}

/*============================================================================
 * OPL DETECTION
 *============================================================================*/

/*
 * Detect OPL chip type via timer-based detection.
 *
 * Algorithm:
 *   1. Reset timer and IRQ: write 0x60 to reg 4, then 0x80 to reg 4
 *   2. Read status: should be 0x00 (no IRQ set)
 *   3. Write 0xFF to timer 1 (reg 2)
 *   4. Start timer 1: write 0x21 to reg 4 (mask timer 2, unmask timer 1)
 *   5. Wait ~80 microseconds (or ~100 status reads)
 *   6. Read status: bits 6+7 should be set (0xC0) if OPL is present
 *   7. Reset timers
 *   8. If OPL detected, check for OPL3 by reading status bit 1
 */
static uint8_t opl_detect(uint16_t port)
{
    uint8_t status1, status2;
    uint8_t i;

    /* Step 1: Reset both timers and IRQ */
    opl_raw_write(port, 0x04, 0x60);  /* Reset T1 & T2 flags */
    opl_raw_write(port, 0x04, 0x80);  /* Enable IRQ reset */

    /* Step 2: Read status - should be ~0x00 */
    status1 = inp(port);

    /* Step 3: Set timer 1 to 0xFF (fastest overflow) */
    opl_raw_write(port, 0x02, 0xFF);

    /* Step 4: Start timer 1, mask timer 2 */
    opl_raw_write(port, 0x04, 0x21);

    /* Step 5: Wait for timer to expire (~80us minimum) */
    for (i = 0; i < 200; i++) {
        (void)inp(port);
    }

    /* Step 6: Read status - bits 6+7 should be set */
    status2 = inp(port);

    /* Step 7: Reset timers */
    opl_raw_write(port, 0x04, 0x60);
    opl_raw_write(port, 0x04, 0x80);

    /* Check detection result */
    if ((status1 & 0xE0) != 0x00) {
        return OPL_TYPE_NONE;  /* Initial status wrong */
    }
    if ((status2 & 0xC0) != 0xC0) {
        return OPL_TYPE_NONE;  /* Timer didn't fire */
    }

    /* OPL detected. Check for OPL3 by reading status register. */
    /* On OPL3, status bit 1 is 0. On OPL2, it can be 1. */
    /* More reliable: try writing to OPL3 NEW register */
    status1 = inp(port);
    if ((status1 & 0x06) == 0x00) {
        return OPL_TYPE_OPL3;
    }

    return OPL_TYPE_OPL2;
}

/*============================================================================
 * PUBLIC API
 *============================================================================*/

uint8_t retro_opl_init(retro_opl_t *opl, uint16_t port_base)
{
    if (!opl) return OPL_TYPE_NONE;

    if (port_base == 0) {
        port_base = OPL_DEFAULT_PORT;
    }

    opl->port_base = port_base;
    memset(opl->reg_cache, 0, sizeof(opl->reg_cache));

    /* Detect chip */
    opl->chip_type = opl_detect(port_base);

    if (opl->chip_type != OPL_TYPE_NONE) {
        /* Reset all registers to silence */
        retro_opl_reset(opl);

        /* If OPL3 detected, enable OPL3 mode and waveform select */
        if (opl->chip_type == OPL_TYPE_OPL3) {
            retro_opl_set_opl3_mode(opl, 1);
        }

        /* Enable waveform select (OPL2 test register bit 5) */
        retro_opl_write_direct(opl, OPL_REG_TEST, 0x20);
    }

    return opl->chip_type;
}

void retro_opl_shutdown(retro_opl_t *opl)
{
    if (!opl || opl->chip_type == OPL_TYPE_NONE) return;

    retro_opl_reset(opl);

    /* Disable OPL3 mode if applicable */
    if (opl->chip_type == OPL_TYPE_OPL3) {
        retro_opl_set_opl3_mode(opl, 0);
    }
}

void retro_opl_write(retro_opl_t *opl, uint8_t reg, uint8_t val)
{
    /* Skip if value hasn't changed (write coalescing) */
    if (opl->reg_cache[0][reg] == val) return;

    opl->reg_cache[0][reg] = val;
    opl_raw_write(opl->port_base, reg, val);
}

void retro_opl_write_direct(retro_opl_t *opl, uint8_t reg, uint8_t val)
{
    opl->reg_cache[0][reg] = val;
    opl_raw_write(opl->port_base, reg, val);
}

void retro_opl_write_secondary(retro_opl_t *opl, uint8_t reg, uint8_t val)
{
    /* Skip if value hasn't changed */
    if (opl->reg_cache[1][reg] == val) return;

    opl->reg_cache[1][reg] = val;
    opl_raw_write_secondary(opl->port_base, reg, val);
}

uint8_t retro_opl_read_cache(const retro_opl_t *opl, uint8_t bank, uint8_t reg)
{
    if (bank >= OPL_NUM_BANKS) return 0;
    return opl->reg_cache[bank][reg];
}

void retro_opl_reset(retro_opl_t *opl)
{
    uint16_t i;

    if (!opl || opl->chip_type == OPL_TYPE_NONE) return;

    /* Clear all registers in bank 0 */
    for (i = 0x01; i <= 0xF5; i++) {
        opl_raw_write(opl->port_base, (uint8_t)i, 0x00);
    }

    /* Clear bank 1 if OPL3 */
    if (opl->chip_type == OPL_TYPE_OPL3) {
        for (i = 0x01; i <= 0xF5; i++) {
            opl_raw_write_secondary(opl->port_base, (uint8_t)i, 0x00);
        }
    }

    memset(opl->reg_cache, 0, sizeof(opl->reg_cache));
}

uint8_t retro_opl_op_offset(uint8_t channel, uint8_t is_carrier)
{
    uint8_t ch = channel % 9;
    if (is_carrier) {
        return op_car_offset[ch];
    }
    return op_mod_offset[ch];
}

void retro_opl_set_opl3_mode(retro_opl_t *opl, uint8_t enable)
{
    if (opl->chip_type != OPL_TYPE_OPL3) return;

    /* OPL3 NEW bit is register 0x05 in bank 1 */
    opl_raw_write_secondary(opl->port_base, OPL_REG_OPL3_ENABLE,
                            enable ? 0x01 : 0x00);
    opl->reg_cache[1][OPL_REG_OPL3_ENABLE] = enable ? 0x01 : 0x00;
}

void retro_opl_key_on(retro_opl_t *opl, uint8_t channel)
{
    uint8_t bank = 0;
    uint8_t ch = channel;
    uint8_t reg_val;

    if (channel >= 9) {
        bank = 1;
        ch = channel - 9;
    }

    reg_val = opl->reg_cache[bank][OPL_REG_KEYON_BLOCK + ch];
    reg_val |= 0x20;  /* Set key-on bit (bit 5) */

    if (bank == 0) {
        retro_opl_write(opl, OPL_REG_KEYON_BLOCK + ch, reg_val);
    } else {
        retro_opl_write_secondary(opl, OPL_REG_KEYON_BLOCK + ch, reg_val);
    }
}

void retro_opl_key_off(retro_opl_t *opl, uint8_t channel)
{
    uint8_t bank = 0;
    uint8_t ch = channel;
    uint8_t reg_val;

    if (channel >= 9) {
        bank = 1;
        ch = channel - 9;
    }

    reg_val = opl->reg_cache[bank][OPL_REG_KEYON_BLOCK + ch];
    reg_val &= ~0x20;  /* Clear key-on bit (bit 5) */

    if (bank == 0) {
        retro_opl_write(opl, OPL_REG_KEYON_BLOCK + ch, reg_val);
    } else {
        retro_opl_write_secondary(opl, OPL_REG_KEYON_BLOCK + ch, reg_val);
    }
}

void retro_opl_set_frequency(retro_opl_t *opl, uint8_t channel,
                             uint16_t fnum, uint8_t block)
{
    uint8_t bank = 0;
    uint8_t ch = channel;
    uint8_t keyon_bit;

    if (channel >= 9) {
        bank = 1;
        ch = channel - 9;
    }

    /* Preserve key-on state */
    keyon_bit = opl->reg_cache[bank][OPL_REG_KEYON_BLOCK + ch] & 0x20;

    /* Write F-Number low 8 bits to register Ax */
    if (bank == 0) {
        retro_opl_write(opl, OPL_REG_FNUM_LO + ch,
                        (uint8_t)(fnum & 0xFF));
        /* Write key-on, block, F-Number high 2 bits to register Bx */
        retro_opl_write(opl, OPL_REG_KEYON_BLOCK + ch,
                        keyon_bit | ((block & 7) << 2) |
                        ((fnum >> 8) & 3));
    } else {
        retro_opl_write_secondary(opl, OPL_REG_FNUM_LO + ch,
                                  (uint8_t)(fnum & 0xFF));
        retro_opl_write_secondary(opl, OPL_REG_KEYON_BLOCK + ch,
                                  keyon_bit | ((block & 7) << 2) |
                                  ((fnum >> 8) & 3));
    }
}
