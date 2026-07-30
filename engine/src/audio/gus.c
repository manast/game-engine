#include "retro/gus.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#define GF1_RATE_CLOCK 617400UL

#ifdef __WATCOMC__
#include <conio.h>
#include <dos.h>
#include <i86.h>
#else
#define inp(port) ((void)(port), 0xFF)
#define inpw(port) ((void)(port), 0xFFFF)
#define outp(port, value) ((void)(port), (void)(value))
#define outpw(port, value) ((void)(port), (void)(value))
#endif

#define GUS_PORT_MIX_CONTROL       0x000
#define GUS_PORT_IRQ_STATUS        0x006
#define GUS_PORT_TIMER_CONTROL     0x008
#define GUS_PORT_TIMER_DATA        0x009
#define GUS_PORT_IRQ_CONTROL       0x00B
#define GUS_PORT_VOICE_SELECT      0x102
#define GUS_PORT_REGISTER_SELECT   0x103
#define GUS_PORT_DATA              0x104
#define GUS_PORT_DATA_HIGH         0x105
#define GUS_PORT_DRAM              0x107

#define GUS_REG_VOICE_CONTROL      0x00
#define GUS_REG_FREQUENCY          0x01
#define GUS_REG_START_HIGH         0x02
#define GUS_REG_START_LOW          0x03
#define GUS_REG_END_HIGH           0x04
#define GUS_REG_END_LOW            0x05
#define GUS_REG_VOLUME_RATE        0x06
#define GUS_REG_VOLUME_START       0x07
#define GUS_REG_VOLUME_END         0x08
#define GUS_REG_VOLUME             0x09
#define GUS_REG_CURRENT_HIGH       0x0A
#define GUS_REG_CURRENT_LOW        0x0B
#define GUS_REG_PAN                0x0C
#define GUS_REG_VOLUME_CONTROL     0x0D
#define GUS_REG_ACTIVE_VOICES      0x0E
#define GUS_REG_IRQ_SOURCE         0x8F
#define GUS_REG_DMA_CONTROL        0x41
#define GUS_REG_DMA_LOW            0x42
#define GUS_REG_DRAM_LOW           0x43
#define GUS_REG_DRAM_HIGH          0x44
#define GUS_REG_TIMER_CONTROL      0x45
#define GUS_REG_TIMER1             0x46
#define GUS_REG_TIMER2             0x47
#define GUS_REG_RESET              0x4C

#define GUS_VOICE_STOPPED          0x01
#define GUS_VOICE_STOP             0x02
#define GUS_VOICE_LOOP             0x08

#define GUS_IRQ_TIMER2             0x08
#define GUS_IRQ_VOICE              0x60
#define GUS_IRQ_DMA                0x80

#define GUS_DMA_ENABLE             0x01
#define GUS_DMA_IRQ_ENABLE         0x20

#define ISA_DMA_MASK               0x0A
#define ISA_DMA_MODE               0x0B
#define ISA_DMA_CLEAR_FF           0x0C
#define ISA_DMA_MEMORY_TO_DEVICE   0x48
#define ISA_DMA_PAGE_CH1           0x83
#define ISA_DMA_PAGE_CH3           0x82

#define GUS_DMA_MAX_CHUNK          0xFFF0UL
#define GUS_DMA_TIMEOUT_TICKS      5UL

#define GUS_TIMER2_IRQ_ENABLE      0x08
#define GUS_TIMER_START2           0x02
#define GUS_TIMER_MASK1            0x20

#define PIC_MASTER_COMMAND         0x20
#define PIC_MASTER_MASK            0x21
#define PIC_SLAVE_COMMAND          0xA0
#define PIC_SLAVE_MASK             0xA1
#define PIC_EOI                    0x20

typedef struct {
    retro_gus_config_t config;
    uint32_t dram_size;
    uint16_t output_rate;
    uint8_t active_voices;
    uint8_t initialized;
    volatile uint8_t pending_ticks;
    volatile uint8_t peak_pending_ticks;
    volatile uint16_t timer_overruns;
    uint16_t timer_divisor;
    uint16_t timer_remainder;
    uint16_t timer_error;
    uint16_t timer_denominator;
    uint8_t timer_running;
#ifdef __WATCOMC__
    void (__interrupt __far *old_irq)(void);
    uint8_t old_master_mask;
    uint8_t old_slave_mask;
    uint8_t irq_installed;
    volatile uint8_t dma_completed;
    uint8_t dma_upload_enabled;
#endif
} retro_gus_state_t;

static retro_gus_state_t g_gus;

#ifdef __WATCOMC__
typedef struct {
    uint16_t start_high;
    uint16_t start_low;
    uint16_t end_high;
    uint16_t end_low;
    uint16_t current_high;
    uint16_t current_low;
    uint16_t wave_rate;
    uint8_t volume;
    uint8_t pan;
    uint8_t mode;
    uint8_t voice;
} gus_voice_start_hw_t;

static gus_voice_start_hw_t g_voice_starts[RETRO_GUS_MAX_ACTIVE_VOICES];

extern void gus_voice_update_batch_asm(
    uint16_t port,
    uint16_t output_rate,
    uint16_t active_voices,
    const retro_gus_voice_update_t __far *updates,
    uint16_t count);
#pragma aux gus_voice_update_batch_asm parm caller [] \
    modify [ax bx cx dx si di es ds]

extern void gus_voice_start_batch_asm(
    uint16_t port,
    const gus_voice_start_hw_t __far *starts,
    uint16_t count);
#pragma aux gus_voice_start_batch_asm parm caller [] \
    modify [ax bx cx dx si di es ds]

typedef char gus_voice_start_asm_layout_must_match[
    sizeof(gus_voice_start_hw_t) == 18 &&
    offsetof(gus_voice_start_hw_t, start_high) == 0 &&
    offsetof(gus_voice_start_hw_t, end_high) == 4 &&
    offsetof(gus_voice_start_hw_t, current_high) == 8 &&
    offsetof(gus_voice_start_hw_t, wave_rate) == 12 &&
    offsetof(gus_voice_start_hw_t, volume) == 14 &&
    offsetof(gus_voice_start_hw_t, voice) == 17 ? 1 : -1];

static uint16_t gus_irq_save_disable(void);
#pragma aux gus_irq_save_disable = \
    "pushf" \
    "cli"   \
    "pop ax" \
    value [ax] \
    modify [];
#else
static uint16_t gus_irq_save_disable(void)
{
    return 0x0200;
}
#endif

static void gus_irq_restore(uint16_t flags)
{
#ifdef __WATCOMC__
    if (flags & 0x0200) {
        _enable();
    }
#else
    (void)flags;
#endif
}

static uint8_t gus_irq_code(uint8_t irq)
{
    switch (irq) {
        case 2:  return 1;
        case 3:  return 3;
        case 5:  return 2;
        case 7:  return 4;
        case 11: return 5;
        case 12: return 6;
        case 15: return 7;
    }
    return 0;
}

static uint8_t gus_dma_code(uint8_t dma)
{
    switch (dma) {
        case 1: return 1;
        case 3: return 2;
        case 5: return 3;
        case 6: return 4;
        case 7: return 5;
    }
    return 0;
}

static uint16_t gus_port(uint16_t offset)
{
    return (uint16_t)(g_gus.config.port + offset);
}

static void gus_delay(void)
{
    uint8_t count;

    for (count = 0; count < 12; count++) {
        (void)inp(gus_port(GUS_PORT_VOICE_SELECT));
    }
}

static void gus_write8(uint8_t reg, uint8_t value)
{
    uint16_t flags = gus_irq_save_disable();

    outp(gus_port(GUS_PORT_REGISTER_SELECT), reg);
    outp(gus_port(GUS_PORT_DATA_HIGH), value);
    gus_delay();
    outp(gus_port(GUS_PORT_DATA_HIGH), value);
    gus_irq_restore(flags);
}

static void gus_write16(uint8_t reg, uint16_t value)
{
    uint16_t flags = gus_irq_save_disable();

    outp(gus_port(GUS_PORT_REGISTER_SELECT), reg);
    outpw(gus_port(GUS_PORT_DATA), value);
    gus_delay();
    outpw(gus_port(GUS_PORT_DATA), value);
    gus_irq_restore(flags);
}

static uint8_t gus_read8(uint8_t reg)
{
    uint8_t value;
    uint16_t flags = gus_irq_save_disable();

    outp(gus_port(GUS_PORT_REGISTER_SELECT), reg);
    gus_delay();
    value = (uint8_t)inp(gus_port(GUS_PORT_DATA_HIGH));
    gus_irq_restore(flags);
    return value;
}

static void gus_select_voice(uint8_t voice)
{
    uint16_t flags = gus_irq_save_disable();

    outp(gus_port(GUS_PORT_VOICE_SELECT), voice);
    outp(gus_port(GUS_PORT_VOICE_SELECT), voice);
    outp(gus_port(GUS_PORT_VOICE_SELECT), voice);
    gus_irq_restore(flags);
}

static void gus_write_address(uint8_t high_reg, uint8_t low_reg,
                              uint32_t address)
{
    retro_gus_address_t encoded;

    retro_gus_encode_address(address, 0, &encoded);
    gus_write16(high_reg, encoded.high);
    gus_write16(low_reg, encoded.low);
}

static void gus_set_dram_address(uint32_t address)
{
    gus_write16(GUS_REG_DRAM_LOW, (uint16_t)address);
    gus_write8(GUS_REG_DRAM_HIGH, (uint8_t)(address >> 16));
}

static void gus_poke(uint32_t address, uint8_t value)
{
    uint16_t flags = gus_irq_save_disable();

    gus_set_dram_address(address);
    outp(gus_port(GUS_PORT_DRAM), value);
    gus_irq_restore(flags);
}

static uint8_t gus_peek(uint32_t address)
{
    uint8_t value;
    uint16_t flags = gus_irq_save_disable();

    gus_set_dram_address(address);
    value = (uint8_t)inp(gus_port(GUS_PORT_DRAM));
    gus_irq_restore(flags);
    return value;
}

static void gus_stop_timers_hw(void)
{
    uint8_t patience;

    for (patience = 0; patience < 16; patience++) {
        outp(gus_port(GUS_PORT_TIMER_CONTROL), 0x04);
        outp(gus_port(GUS_PORT_TIMER_DATA), 0x00);
        outp(gus_port(GUS_PORT_TIMER_DATA), 0x60);
        outp(gus_port(GUS_PORT_TIMER_DATA), 0xE0);
        outp(gus_port(GUS_PORT_TIMER_DATA), 0x80);
        if ((inp(gus_port(GUS_PORT_TIMER_CONTROL)) & 0xE0) == 0) {
            break;
        }
    }

    gus_write8(GUS_REG_TIMER_CONTROL, 0x0C);
    gus_write8(GUS_REG_TIMER1, 0);
    gus_write8(GUS_REG_TIMER2, 0);
    gus_write8(GUS_REG_TIMER_CONTROL, 0);
}

static void gus_stop_all_voices_hw(void)
{
    uint8_t voice;
    uint16_t patience;

    for (voice = 0; voice < RETRO_GUS_MAX_ACTIVE_VOICES; voice++) {
        gus_select_voice(voice);
        gus_write8(GUS_REG_VOICE_CONTROL,
                   GUS_VOICE_STOPPED | GUS_VOICE_STOP);
        gus_write8(GUS_REG_VOLUME_CONTROL,
                   GUS_VOICE_STOPPED | GUS_VOICE_STOP);
        gus_write16(GUS_REG_VOLUME, 0);
    }

    gus_select_voice(0);
    for (patience = 0; patience < 256; patience++) {
        if ((gus_read8(GUS_REG_IRQ_SOURCE) & 0xC0) == 0xC0) {
            break;
        }
    }
}

static void gus_drain_irqs(void)
{
    uint8_t status;
    uint16_t patience;

    for (patience = 0; patience < 256; patience++) {
        status = (uint8_t)inp(gus_port(GUS_PORT_IRQ_STATUS));
        if (status & GUS_IRQ_DMA) {
            (void)gus_read8(GUS_REG_DMA_CONTROL);
        } else if (status & GUS_IRQ_VOICE) {
            (void)gus_read8(GUS_REG_IRQ_SOURCE);
        } else if (status & 0x0C) {
            gus_stop_timers_hw();
        } else {
            break;
        }
    }
}

static void gus_program_config(void)
{
    uint8_t irq_value = gus_irq_code(g_gus.config.irq1);
    uint8_t dma_value = gus_dma_code(g_gus.config.dma1);

    if (g_gus.config.irq1 == g_gus.config.irq2) {
        irq_value |= 0x40;
    } else {
        irq_value |= (uint8_t)(gus_irq_code(g_gus.config.irq2) << 3);
    }

    if (g_gus.config.dma1 == g_gus.config.dma2) {
        dma_value |= 0x40;
    } else {
        dma_value |= (uint8_t)(gus_dma_code(g_gus.config.dma2) << 3);
    }

    outp(gus_port(GUS_PORT_MIX_CONTROL), 0x48);
    outp(gus_port(GUS_PORT_IRQ_CONTROL), irq_value);
    outp(gus_port(GUS_PORT_MIX_CONTROL), 0x08);
    outp(gus_port(GUS_PORT_IRQ_CONTROL), dma_value);
}

static int gus_reset_and_detect(void)
{
    uint8_t held;
    uint8_t released;
    uint8_t output;

    gus_write8(GUS_REG_RESET, 0x00);
#ifdef __WATCOMC__
    delay(20);
#endif
    held = gus_read8(GUS_REG_RESET);

    gus_write8(GUS_REG_RESET, 0x01);
#ifdef __WATCOMC__
    delay(1);
#endif
    released = gus_read8(GUS_REG_RESET);

    gus_write8(GUS_REG_RESET, 0x03);
    output = gus_read8(GUS_REG_RESET);

    if (held == 0xFF && released == 0xFF && output == 0xFF) {
        return 0;
    }
    return (held & 7) == 0 && (released & 7) == 1 &&
           (output & 7) == 3;
}

static uint32_t gus_probe_dram(void)
{
    uint8_t bank;
    uint32_t address;
    uint32_t size = 0;

    gus_poke(0, 0x55);
    gus_poke(1, 0xAA);
    if (gus_peek(0) != 0x55 || gus_peek(1) != 0xAA) {
        return 0;
    }
    size = RETRO_GUS_DRAM_BANK_SIZE;

    for (bank = 1; bank < 4; bank++) {
        address = (uint32_t)bank * RETRO_GUS_DRAM_BANK_SIZE;
        gus_poke(0, 0x55);
        gus_poke(1, 0xAA);
        gus_poke(address, 0x33);
        gus_poke(address + 1, 0x99);

        if (gus_peek(0) != 0x55 || gus_peek(1) != 0xAA ||
            gus_peek(address) != 0x33 || gus_peek(address + 1) != 0x99) {
            break;
        }

        gus_poke(address + RETRO_GUS_DRAM_BANK_SIZE - 2, 0x11);
        gus_poke(address + RETRO_GUS_DRAM_BANK_SIZE - 1, 0x55);
        if (gus_peek(address + RETRO_GUS_DRAM_BANK_SIZE - 2) != 0x11 ||
            gus_peek(address + RETRO_GUS_DRAM_BANK_SIZE - 1) != 0x55) {
            break;
        }
        size += RETRO_GUS_DRAM_BANK_SIZE;
    }

    return size;
}

static uint16_t gus_next_timer_divisor(void)
{
    uint16_t divisor = g_gus.timer_divisor;

    g_gus.timer_error = (uint16_t)(g_gus.timer_error +
                                   g_gus.timer_remainder);
    if (g_gus.timer_error >= g_gus.timer_denominator) {
        g_gus.timer_error = (uint16_t)(g_gus.timer_error -
                                       g_gus.timer_denominator);
        divisor++;
    }
    return divisor;
}

#ifdef __WATCOMC__
static void gus_publish_timer_tick(void)
{
    if (g_gus.pending_ticks != 0xFF) {
        g_gus.pending_ticks++;
        if (g_gus.pending_ticks > g_gus.peak_pending_ticks) {
            g_gus.peak_pending_ticks = g_gus.pending_ticks;
        }
    } else if (g_gus.timer_overruns != 0xFFFF) {
        g_gus.timer_overruns++;
    }
}

static uint8_t gus_effective_irq(void)
{
    return g_gus.config.irq1 == 2 ? 9 : g_gus.config.irq1;
}

static uint32_t gus_bios_ticks(void)
{
    volatile uint32_t __far *ticks =
        (volatile uint32_t __far *)MK_FP(0x0040, 0x006C);
    uint32_t first;
    uint32_t second;

    do {
        first = *ticks;
        second = *ticks;
    } while (first != second);
    return first;
}

static uint16_t gus_dma_page_port(uint8_t dma)
{
    return dma == 1 ? ISA_DMA_PAGE_CH1 : ISA_DMA_PAGE_CH3;
}

static void gus_mask_dma(uint8_t dma)
{
    outp(ISA_DMA_MASK, (uint8_t)(dma | 0x04));
}

static int gus_dma_upload_chunk(uint32_t dram_address,
                                uint32_t physical_address,
                                uint16_t length)
{
    uint8_t dma = g_gus.config.dma1;
    uint16_t count = (uint16_t)(length - 1);
    uint16_t address_port = (uint16_t)(dma << 1);
    uint16_t flags;
    uint32_t started;

    flags = gus_irq_save_disable();
    g_gus.dma_completed = 0;
    gus_write8(GUS_REG_DMA_CONTROL, 0);
    (void)gus_read8(GUS_REG_DMA_CONTROL);

    gus_mask_dma(dma);
    outp(ISA_DMA_CLEAR_FF, 0);
    outp(ISA_DMA_MODE, (uint8_t)(ISA_DMA_MEMORY_TO_DEVICE | dma));
    outp(address_port, (uint8_t)physical_address);
    outp(address_port, (uint8_t)(physical_address >> 8));
    outp(gus_dma_page_port(dma), (uint8_t)(physical_address >> 16));
    outp((uint16_t)(address_port + 1), (uint8_t)count);
    outp((uint16_t)(address_port + 1), (uint8_t)(count >> 8));

    gus_write16(GUS_REG_DMA_LOW, (uint16_t)(dram_address >> 4));
    outp(ISA_DMA_MASK, dma);
    gus_write8(GUS_REG_DMA_CONTROL,
               GUS_DMA_ENABLE | GUS_DMA_IRQ_ENABLE);
    gus_irq_restore(flags);

    started = gus_bios_ticks();
    while (!g_gus.dma_completed) {
        if ((uint32_t)(gus_bios_ticks() - started) >=
            GUS_DMA_TIMEOUT_TICKS) {
            flags = gus_irq_save_disable();
            gus_mask_dma(dma);
            gus_write8(GUS_REG_DMA_CONTROL, 0);
            (void)gus_read8(GUS_REG_DMA_CONTROL);
            gus_irq_restore(flags);
            return 0;
        }
    }

    flags = gus_irq_save_disable();
    gus_mask_dma(dma);
    gus_irq_restore(flags);
    return 1;
}

static uint8_t gus_irq_vector(uint8_t irq)
{
    return irq < 8 ? (uint8_t)(0x08 + irq) : (uint8_t)(0x68 + irq);
}

static void __interrupt __far gus_irq_handler(void)
{
    uint8_t status;
    uint8_t pass;
    uint16_t divisor;
    uint16_t register_port = gus_port(GUS_PORT_REGISTER_SELECT);
    uint16_t data_high_port = gus_port(GUS_PORT_DATA_HIGH);

    for (pass = 0; pass < 32; pass++) {
        status = (uint8_t)inp(gus_port(GUS_PORT_IRQ_STATUS));
        if (status & GUS_IRQ_DMA) {
            gus_write8(GUS_REG_DMA_CONTROL, 0);
            (void)gus_read8(GUS_REG_DMA_CONTROL);
            g_gus.dma_completed = 1;
        }
        if (status & GUS_IRQ_VOICE) {
            (void)gus_read8(GUS_REG_IRQ_SOURCE);
        }
        if (status & 0x0C) {
            outp(register_port, GUS_REG_TIMER_CONTROL);
            outp(data_high_port, 0);
            if (g_gus.timer_running) {
                divisor = gus_next_timer_divisor();
                outp(register_port, GUS_REG_TIMER2);
                outp(data_high_port, (uint8_t)(256U - divisor));
                outp(register_port, GUS_REG_TIMER_CONTROL);
                outp(data_high_port, GUS_TIMER2_IRQ_ENABLE);
                if (status & GUS_IRQ_TIMER2) {
                    gus_publish_timer_tick();
                }
            }
        }
        if ((status & (GUS_IRQ_DMA | GUS_IRQ_VOICE | 0x0C)) == 0) {
            break;
        }
    }

    if (gus_effective_irq() >= 8) {
        outp(PIC_SLAVE_COMMAND, PIC_EOI);
    }
    outp(PIC_MASTER_COMMAND, PIC_EOI);
}

static void gus_install_irq(void)
{
    uint8_t irq = gus_effective_irq();
    uint16_t flags = gus_irq_save_disable();

    g_gus.old_master_mask = (uint8_t)inp(PIC_MASTER_MASK);
    g_gus.old_slave_mask = (uint8_t)inp(PIC_SLAVE_MASK);
    g_gus.old_irq = _dos_getvect(gus_irq_vector(irq));
    _dos_setvect(gus_irq_vector(irq), gus_irq_handler);

    if (irq >= 8) {
        outp(PIC_SLAVE_MASK,
             g_gus.old_slave_mask & (uint8_t)~(1U << (irq - 8)));
        outp(PIC_MASTER_MASK,
             g_gus.old_master_mask & (uint8_t)~(1U << 2));
    } else {
        outp(PIC_MASTER_MASK,
             g_gus.old_master_mask & (uint8_t)~(1U << irq));
    }
    g_gus.irq_installed = 1;
    gus_irq_restore(flags);
}

static void gus_uninstall_irq(void)
{
    uint8_t irq;
    uint16_t flags;

    if (!g_gus.irq_installed) {
        return;
    }

    irq = gus_effective_irq();
    flags = gus_irq_save_disable();
    _dos_setvect(gus_irq_vector(irq), g_gus.old_irq);
    outp(PIC_SLAVE_MASK, g_gus.old_slave_mask);
    outp(PIC_MASTER_MASK, g_gus.old_master_mask);
    g_gus.irq_installed = 0;
    gus_irq_restore(flags);
}
#endif

static void gus_skip_spaces(const char **cursor)
{
    while (**cursor == ' ' || **cursor == '\t') {
        (*cursor)++;
    }
}

static int gus_parse_number(const char **cursor, uint8_t radix,
                            uint32_t maximum, uint32_t *result)
{
    uint32_t value = 0;
    uint8_t digits = 0;

    gus_skip_spaces(cursor);
    while (**cursor) {
        uint8_t digit;
        char ch = **cursor;

        if (ch >= '0' && ch <= '9') {
            digit = (uint8_t)(ch - '0');
        } else if (ch >= 'a' && ch <= 'f') {
            digit = (uint8_t)(ch - 'a' + 10);
        } else if (ch >= 'A' && ch <= 'F') {
            digit = (uint8_t)(ch - 'A' + 10);
        } else {
            break;
        }

        if (digit >= radix || digit > maximum ||
            value > (maximum - digit) / radix) {
            return 0;
        }
        value = value * radix + digit;
        digits++;
        (*cursor)++;
    }

    if (digits == 0) {
        return 0;
    }

    *result = value;
    return 1;
}

static int gus_parse_separator(const char **cursor)
{
    gus_skip_spaces(cursor);
    if (**cursor != ',') {
        return 0;
    }
    (*cursor)++;
    return 1;
}

int retro_gus_parse_ultrasnd(const char *value, retro_gus_config_t *config)
{
    retro_gus_config_t parsed;
    const char *cursor;
    uint32_t number;

    if (!value || !config) {
        return 0;
    }

    memset(&parsed, 0, sizeof(parsed));
    cursor = value;

    if (!gus_parse_number(&cursor, 16, 0xFFFFUL, &number)) return 0;
    parsed.port = (uint16_t)number;
    if (!gus_parse_separator(&cursor)) return 0;
    if (!gus_parse_number(&cursor, 10, 7, &number)) return 0;
    parsed.dma1 = (uint8_t)number;
    if (!gus_parse_separator(&cursor)) return 0;
    if (!gus_parse_number(&cursor, 10, 7, &number)) return 0;
    parsed.dma2 = (uint8_t)number;
    if (!gus_parse_separator(&cursor)) return 0;
    if (!gus_parse_number(&cursor, 10, 15, &number)) return 0;
    parsed.irq1 = (uint8_t)number;
    if (!gus_parse_separator(&cursor)) return 0;
    if (!gus_parse_number(&cursor, 10, 15, &number)) return 0;
    parsed.irq2 = (uint8_t)number;

    gus_skip_spaces(&cursor);
    if (*cursor != '\0') {
        return 0;
    }

    *config = parsed;
    return 1;
}

int retro_gus_validate_config(const retro_gus_config_t *config)
{
    if (!config || config->port < 0x200 || config->port > 0x3F0 ||
        (config->port & 0x0F) != 0) {
        return 0;
    }
    return gus_dma_code(config->dma1) != 0 &&
           gus_dma_code(config->dma2) != 0 &&
           gus_irq_code(config->irq1) != 0 &&
           gus_irq_code(config->irq2) != 0;
}

uint8_t retro_gus_active_voices(uint8_t requested)
{
    if (requested < RETRO_GUS_MIN_ACTIVE_VOICES) {
        return RETRO_GUS_MIN_ACTIVE_VOICES;
    }
    if (requested > RETRO_GUS_MAX_ACTIVE_VOICES) {
        return RETRO_GUS_MAX_ACTIVE_VOICES;
    }
    return requested;
}

uint32_t retro_gus_output_rate(uint8_t active_voices)
{
    active_voices = retro_gus_active_voices(active_voices);
    return GF1_RATE_CLOCK / active_voices;
}

uint16_t retro_gus_wave_rate(uint32_t sample_rate, uint8_t active_voices)
{
    uint32_t output_rate = retro_gus_output_rate(active_voices);
    uint32_t rate;

    if (sample_rate > 0x3FFFFFUL) {
        return 0xFFFFU;
    }

    rate = (sample_rate << 10) / output_rate;
    if (rate > 0xFFFFUL) {
        rate = 0xFFFFUL;
    }
    return (uint16_t)rate;
}

static uint16_t gus_current_wave_rate(uint32_t sample_rate)
{
    uint32_t rate;

    if (sample_rate > 0x3FFFFFUL) {
        return 0xFFFFU;
    }

    rate = (sample_rate << 10) / g_gus.output_rate;
    return rate > 0xFFFFUL ? 0xFFFFU : (uint16_t)rate;
}

uint16_t retro_gus_volume(uint8_t volume)
{
    uint32_t linear;
    uint8_t exponent = 7;

    if (volume == 0) {
        return 0;
    }
    if (volume > 64) {
        volume = 64;
    }

    linear = ((uint32_t)volume * 0xFFFFUL) / 64UL;
    linear--;
    while (linear > 0xFFUL && exponent < 15) {
        linear >>= 1;
        exponent++;
    }
    return (uint16_t)(((uint16_t)exponent << 12) |
                      ((uint16_t)linear << 4));
}

void retro_gus_encode_address(uint32_t byte_address, uint16_t fraction,
                              retro_gus_address_t *encoded)
{
    uint32_t fixed_address;

    if (!encoded) {
        return;
    }

    byte_address &= 0xFFFFFUL;
    fixed_address = (byte_address << 9) | (fraction & 0x01E0U);
    encoded->high = (uint16_t)(fixed_address >> 16);
    encoded->low = (uint16_t)fixed_address;
}

void retro_gus_dram_allocator_init(retro_gus_dram_allocator_t *allocator,
                                   uint32_t capacity)
{
    if (!allocator) {
        return;
    }

    allocator->capacity = capacity;
    allocator->cursor = 0;
}

int retro_gus_dram_alloc(retro_gus_dram_allocator_t *allocator,
                         uint32_t size, uint32_t *address)
{
    uint32_t start;
    uint32_t bank_offset;

    if (!allocator || !address || size == 0 ||
        size > RETRO_GUS_DRAM_BANK_SIZE) {
        return 0;
    }

    start = (allocator->cursor + RETRO_GUS_DRAM_ALIGNMENT - 1) &
            ~(RETRO_GUS_DRAM_ALIGNMENT - 1);
    bank_offset = start & (RETRO_GUS_DRAM_BANK_SIZE - 1);
    if (size > RETRO_GUS_DRAM_BANK_SIZE - bank_offset) {
        start = (start + RETRO_GUS_DRAM_BANK_SIZE - 1) &
                ~(RETRO_GUS_DRAM_BANK_SIZE - 1);
    }

    if (start > allocator->capacity ||
        size > allocator->capacity - start) {
        return 0;
    }

    *address = start;
    allocator->cursor = start + size;
    return 1;
}

retro_gus_error_t retro_gus_init(const retro_gus_config_t *config)
{
    retro_gus_config_t parsed;
    const char *ultrasnd;

    if (g_gus.initialized) {
        retro_gus_shutdown();
    }

    if (!config) {
        ultrasnd = getenv("ULTRASND");
        if (!ultrasnd || !retro_gus_parse_ultrasnd(ultrasnd, &parsed)) {
            return RETRO_GUS_ERR_ENV;
        }
        config = &parsed;
    }
    if (!retro_gus_validate_config(config)) {
        return RETRO_GUS_ERR_CONFIG;
    }

    memset(&g_gus, 0, sizeof(g_gus));
    g_gus.config = *config;
#ifdef __WATCOMC__
    g_gus.dma_upload_enabled = config->dma1 == 1 || config->dma1 == 3;
#endif
    if (!gus_reset_and_detect()) {
        memset(&g_gus, 0, sizeof(g_gus));
        return RETRO_GUS_ERR_NOT_FOUND;
    }

    gus_write8(GUS_REG_DMA_CONTROL, 0);
    (void)gus_read8(GUS_REG_DMA_CONTROL);
    gus_stop_all_voices_hw();
    gus_stop_timers_hw();
    gus_drain_irqs();
    gus_program_config();

    g_gus.dram_size = gus_probe_dram();
    if (g_gus.dram_size == 0) {
        gus_write8(GUS_REG_RESET, 0);
        memset(&g_gus, 0, sizeof(g_gus));
        return RETRO_GUS_ERR_NO_DRAM;
    }

    g_gus.active_voices = RETRO_GUS_MIN_ACTIVE_VOICES;
    g_gus.output_rate = (uint16_t)retro_gus_output_rate(
        g_gus.active_voices);
    gus_write8(GUS_REG_ACTIVE_VOICES,
               (uint8_t)(0xC0 | (g_gus.active_voices - 1)));
#ifdef __WATCOMC__
    gus_install_irq();
#endif
    g_gus.initialized = 1;
    gus_write8(GUS_REG_RESET, 0x07);
    return RETRO_GUS_OK;
}

void retro_gus_shutdown(void)
{
    if (!g_gus.initialized) {
        return;
    }

    retro_gus_timer_stop();
    gus_write8(GUS_REG_RESET, 0x03);
    gus_stop_all_voices_hw();
    gus_drain_irqs();
    gus_write8(GUS_REG_RESET, 0x00);
#ifdef __WATCOMC__
    gus_uninstall_irq();
#endif
    memset(&g_gus, 0, sizeof(g_gus));
}

int retro_gus_is_initialized(void)
{
    return g_gus.initialized != 0;
}

uint32_t retro_gus_get_dram_size(void)
{
    return g_gus.dram_size;
}

uint8_t retro_gus_get_active_voices(void)
{
    return g_gus.active_voices;
}

retro_gus_error_t retro_gus_set_active_voices(uint8_t voices)
{
    uint16_t flags;

    if (!g_gus.initialized) {
        return RETRO_GUS_ERR_NOT_INITIALIZED;
    }

    voices = retro_gus_active_voices(voices);
    flags = gus_irq_save_disable();
    gus_write8(GUS_REG_RESET, 0x05);
    gus_write8(GUS_REG_ACTIVE_VOICES, (uint8_t)(0xC0 | (voices - 1)));
    g_gus.active_voices = voices;
    g_gus.output_rate = (uint16_t)retro_gus_output_rate(voices);
    gus_write8(GUS_REG_RESET, 0x07);
    gus_irq_restore(flags);
    return RETRO_GUS_OK;
}

retro_gus_error_t retro_gus_upload(uint32_t address,
                                   const uint8_t *source,
                                   uint32_t length)
{
    uint32_t chunk;
    uint16_t address_low;
    uint16_t data_port;
    uint16_t dram_port;
    uint16_t flags;

    if (!g_gus.initialized) {
        return RETRO_GUS_ERR_NOT_INITIALIZED;
    }
    if ((!source && length != 0) || address > g_gus.dram_size ||
        length > g_gus.dram_size - address) {
        return RETRO_GUS_ERR_RANGE;
    }

#ifdef __WATCOMC__
    while (g_gus.dma_upload_enabled && length >= 16 &&
           (address & 15UL) == 0) {
        uint32_t physical_address =
            ((uint32_t)FP_SEG(source) << 4) + FP_OFF(source);
        uint32_t dma_length =
            0x10000UL - (physical_address & 0xFFFFUL);

        if (dma_length > length) {
            dma_length = length;
        }
        if (dma_length > GUS_DMA_MAX_CHUNK) {
            dma_length = GUS_DMA_MAX_CHUNK;
        }
        dma_length &= ~15UL;

        if (dma_length == 0) {
            dma_length = 16;
        } else if (gus_dma_upload_chunk(address, physical_address,
                                        (uint16_t)dma_length) &&
                   gus_peek(address) == source[0] &&
                   gus_peek(address + dma_length - 1) ==
                       source[(uint16_t)dma_length - 1]) {
            source += (uint16_t)dma_length;
            address += dma_length;
            length -= dma_length;
            continue;
        } else {
            g_gus.dma_upload_enabled = 0;
            break;
        }

        chunk = dma_length;
        gus_write8(GUS_REG_DRAM_HIGH, (uint8_t)(address >> 16));
        flags = gus_irq_save_disable();
        outp(gus_port(GUS_PORT_REGISTER_SELECT), GUS_REG_DRAM_LOW);
        data_port = gus_port(GUS_PORT_DATA);
        dram_port = gus_port(GUS_PORT_DRAM);
        address_low = (uint16_t)address;
        while (chunk != 0) {
            outpw(data_port, address_low++);
            outp(dram_port, *source++);
            address++;
            length--;
            chunk--;
        }
        gus_irq_restore(flags);
    }
#endif

    while (length != 0) {
        chunk = 0x10000UL - (address & 0xFFFFUL);
        if (chunk > length) {
            chunk = length;
        }

        gus_write8(GUS_REG_DRAM_HIGH, (uint8_t)(address >> 16));
        flags = gus_irq_save_disable();
        outp(gus_port(GUS_PORT_REGISTER_SELECT), GUS_REG_DRAM_LOW);
        data_port = gus_port(GUS_PORT_DATA);
        dram_port = gus_port(GUS_PORT_DRAM);
        address_low = (uint16_t)address;
        while (chunk != 0) {
            outpw(data_port, address_low++);
            outp(dram_port, *source++);
            address++;
            length--;
            chunk--;
        }
        gus_irq_restore(flags);
    }
    return RETRO_GUS_OK;
}

void retro_gus_voice_stop(uint8_t voice)
{
    uint16_t flags;

    if (!g_gus.initialized || voice >= g_gus.active_voices) {
        return;
    }

    flags = gus_irq_save_disable();
    gus_select_voice(voice);
    gus_write8(GUS_REG_VOICE_CONTROL,
               GUS_VOICE_STOPPED | GUS_VOICE_STOP);
    gus_write8(GUS_REG_VOLUME_CONTROL,
               GUS_VOICE_STOPPED | GUS_VOICE_STOP);
    gus_write16(GUS_REG_VOLUME, 0);
    gus_irq_restore(flags);
}

void retro_gus_voice_set_frequency(uint8_t voice, uint32_t frequency)
{
    uint16_t flags;

    if (!g_gus.initialized || voice >= g_gus.active_voices) {
        return;
    }
    flags = gus_irq_save_disable();
    gus_select_voice(voice);
    gus_write16(GUS_REG_FREQUENCY,
                gus_current_wave_rate(frequency));
    gus_irq_restore(flags);
}

void retro_gus_voice_set_volume(uint8_t voice, uint8_t volume)
{
    uint16_t flags;

    if (!g_gus.initialized || voice >= g_gus.active_voices) {
        return;
    }
    flags = gus_irq_save_disable();
    gus_select_voice(voice);
    gus_write16(GUS_REG_VOLUME, retro_gus_volume(volume));
    gus_irq_restore(flags);
}

void retro_gus_voice_set_pan(uint8_t voice, uint8_t pan)
{
    uint16_t flags;

    if (!g_gus.initialized || voice >= g_gus.active_voices) {
        return;
    }
    if (pan > 15) {
        pan = 15;
    }
    flags = gus_irq_save_disable();
    gus_select_voice(voice);
    gus_write8(GUS_REG_PAN, pan);
    gus_irq_restore(flags);
}

void retro_gus_voice_update_batch(const retro_gus_voice_update_t *updates,
                                  uint16_t count)
{
    uint16_t index;

    if (!g_gus.initialized || !updates || count == 0) {
        return;
    }

#ifdef __WATCOMC__
    gus_voice_update_batch_asm(g_gus.config.port,
                               g_gus.output_rate,
                               g_gus.active_voices,
                               updates,
                               count);
#else
    for (index = 0; index < count; index++) {
        const retro_gus_voice_update_t *update = &updates[index];

        if (update->voice >= g_gus.active_voices) {
            continue;
        }
        if (update->flags & RETRO_GUS_UPDATE_FREQUENCY) {
            retro_gus_voice_set_frequency(update->voice,
                                          update->frequency);
        }
        if (update->flags & RETRO_GUS_UPDATE_VOLUME) {
            retro_gus_voice_set_volume(update->voice, update->volume);
        }
    }
#endif
}

retro_gus_error_t retro_gus_voice_start(uint8_t voice,
                                        const retro_gus_voice_t *params)
{
    uint8_t mode;
    uint16_t flags;

    if (!g_gus.initialized) {
        return RETRO_GUS_ERR_NOT_INITIALIZED;
    }
    if (!params || voice >= g_gus.active_voices ||
        params->start >= params->end || params->end > g_gus.dram_size ||
        params->position < params->start ||
        params->position >= params->end ||
        (params->looping && (params->loop_start < params->start ||
                             params->loop_start >= params->end))) {
        return RETRO_GUS_ERR_RANGE;
    }

    mode = params->looping ? GUS_VOICE_LOOP : 0;
    flags = gus_irq_save_disable();
    gus_select_voice(voice);
    gus_write8(GUS_REG_VOICE_CONTROL,
               GUS_VOICE_STOPPED | GUS_VOICE_STOP);
    gus_write8(GUS_REG_VOLUME_CONTROL,
               GUS_VOICE_STOPPED | GUS_VOICE_STOP);
    gus_write16(GUS_REG_FREQUENCY,
                gus_current_wave_rate(params->frequency));
    gus_write_address(GUS_REG_START_HIGH, GUS_REG_START_LOW,
                      params->looping ? params->loop_start : params->start);
    gus_write_address(GUS_REG_END_HIGH, GUS_REG_END_LOW, params->end - 1);
    gus_write_address(GUS_REG_CURRENT_HIGH, GUS_REG_CURRENT_LOW,
                      params->position);
    gus_write8(GUS_REG_VOLUME_RATE, 0);
    gus_write8(GUS_REG_VOLUME_START, 0xF0);
    gus_write8(GUS_REG_VOLUME_END, 0xF0);
    gus_write16(GUS_REG_VOLUME, retro_gus_volume(params->volume));
    gus_write8(GUS_REG_PAN, params->pan > 15 ? 15 : params->pan);
    gus_write8(GUS_REG_VOLUME_CONTROL, 0);
    gus_write8(GUS_REG_VOICE_CONTROL, mode);
    gus_irq_restore(flags);
    return RETRO_GUS_OK;
}

retro_gus_error_t retro_gus_voice_start_batch(
    const retro_gus_voice_start_t *starts, uint16_t count)
{
    uint16_t index;

    if (!g_gus.initialized) {
        return RETRO_GUS_ERR_NOT_INITIALIZED;
    }
    if ((!starts && count != 0) ||
        count > RETRO_GUS_MAX_ACTIVE_VOICES) {
        return RETRO_GUS_ERR_RANGE;
    }

    for (index = 0; index < count; index++) {
        const retro_gus_voice_start_t *start = &starts[index];

        if (start->voice >= g_gus.active_voices ||
            start->start >= start->end ||
            start->end > g_gus.dram_size ||
            start->position < start->start ||
            start->position >= start->end ||
            (start->looping &&
             (start->loop_start < start->start ||
              start->loop_start >= start->end))) {
            return RETRO_GUS_ERR_RANGE;
        }
    }

#ifdef __WATCOMC__
    for (index = 0; index < count; index++) {
        const retro_gus_voice_start_t *start = &starts[index];
        gus_voice_start_hw_t *hardware = &g_voice_starts[index];
        retro_gus_address_t encoded;
        uint32_t start_address = start->looping
                               ? start->loop_start : start->start;

        retro_gus_encode_address(start_address, 0, &encoded);
        hardware->start_high = encoded.high;
        hardware->start_low = encoded.low;
        retro_gus_encode_address(start->end - 1, 0, &encoded);
        hardware->end_high = encoded.high;
        hardware->end_low = encoded.low;
        retro_gus_encode_address(start->position, 0, &encoded);
        hardware->current_high = encoded.high;
        hardware->current_low = encoded.low;
        hardware->wave_rate = gus_current_wave_rate(start->frequency);
        hardware->volume = start->volume > 64 ? 64 : start->volume;
        hardware->pan = start->pan > 15 ? 15 : start->pan;
        hardware->mode = start->looping ? GUS_VOICE_LOOP : 0;
        hardware->voice = start->voice;
    }
    gus_voice_start_batch_asm(g_gus.config.port, g_voice_starts, count);
#else
    for (index = 0; index < count; index++) {
        retro_gus_voice_t voice;
        const retro_gus_voice_start_t *start = &starts[index];

        voice.start = start->start;
        voice.loop_start = start->loop_start;
        voice.end = start->end;
        voice.position = start->position;
        voice.frequency = start->frequency;
        voice.volume = start->volume;
        voice.pan = start->pan;
        voice.looping = start->looping;
        retro_gus_voice_start(start->voice, &voice);
    }
#endif
    return RETRO_GUS_OK;
}

retro_gus_error_t retro_gus_timer_set_bpm(uint8_t bpm)
{
    uint16_t flags;
    uint16_t denominator;
    uint16_t divisor;

    if (!g_gus.initialized) {
        return RETRO_GUS_ERR_NOT_INITIALIZED;
    }
    if (bpm < 32) {
        return RETRO_GUS_ERR_RANGE;
    }

    denominator = (uint16_t)bpm * 2U;
    flags = gus_irq_save_disable();
    g_gus.timer_denominator = denominator;
    g_gus.timer_divisor = (uint16_t)(15625U / denominator);
    g_gus.timer_remainder = (uint16_t)(15625U % denominator);
    g_gus.timer_error = 0;
    if (g_gus.timer_running) {
        divisor = gus_next_timer_divisor();
        gus_write8(GUS_REG_TIMER2, (uint8_t)(256U - divisor));
    }
    gus_irq_restore(flags);
    return RETRO_GUS_OK;
}

retro_gus_error_t retro_gus_timer_start(uint8_t bpm)
{
    retro_gus_error_t error;
    uint16_t flags;
    uint16_t divisor;

    error = retro_gus_timer_set_bpm(bpm);
    if (error != RETRO_GUS_OK) {
        return error;
    }

    flags = gus_irq_save_disable();
    gus_stop_timers_hw();
    g_gus.pending_ticks = 0;
    g_gus.peak_pending_ticks = 0;
    g_gus.timer_overruns = 0;
    g_gus.timer_running = 1;
    divisor = gus_next_timer_divisor();
    gus_write8(GUS_REG_TIMER2, (uint8_t)(256U - divisor));
    gus_write8(GUS_REG_TIMER_CONTROL, GUS_TIMER2_IRQ_ENABLE);
    outp(gus_port(GUS_PORT_TIMER_CONTROL), 0x04);
    outp(gus_port(GUS_PORT_TIMER_DATA), 0xE0);
    outp(gus_port(GUS_PORT_TIMER_DATA), 0x80);
    outp(gus_port(GUS_PORT_TIMER_DATA), 0x60);
    outp(gus_port(GUS_PORT_TIMER_DATA),
         GUS_TIMER_MASK1 | GUS_TIMER_START2);
    gus_irq_restore(flags);
    return RETRO_GUS_OK;
}

void retro_gus_timer_stop(void)
{
    uint16_t flags;

    if (!g_gus.initialized) {
        return;
    }

    flags = gus_irq_save_disable();
    g_gus.timer_running = 0;
    gus_stop_timers_hw();
    g_gus.pending_ticks = 0;
    gus_irq_restore(flags);
}

uint8_t retro_gus_timer_take_ticks(void)
{
    uint8_t ticks;
    uint16_t flags = gus_irq_save_disable();

    ticks = g_gus.pending_ticks;
    g_gus.pending_ticks = 0;
    gus_irq_restore(flags);
    return ticks;
}

uint16_t retro_gus_get_timer_overruns(void)
{
    uint16_t overruns;
    uint16_t flags = gus_irq_save_disable();

    overruns = g_gus.timer_overruns;
    gus_irq_restore(flags);
    return overruns;
}

uint8_t retro_gus_get_timer_peak_pending(void)
{
    uint8_t peak;
    uint16_t flags = gus_irq_save_disable();

    peak = g_gus.peak_pending_ticks;
    gus_irq_restore(flags);
    return peak;
}
