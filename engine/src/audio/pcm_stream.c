/**
 * @file pcm_stream.c
 * @brief Light Sound Blaster sound effects with a steady cost per frame
 */

#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <stdlib.h>
#include <retro/pcm_stream.h>

#define BUFFER_BYTES 2048U          /* a power of two */
#define LEAD_BYTES   384U           /* mixed ahead: two frames and a bit */
#define SILENCE      0x80

typedef struct {
    const uint8_t __far *next;
    uint16_t left;
    uint8_t priority;
} voice_t;

static voice_t g_voices[RETRO_PCM_VOICES];
static uint8_t __far *g_buffer;
static unsigned g_block;            /* DOS memory block */
static uint16_t g_written;          /* where mixing goes on */
static uint16_t g_base;
static uint8_t g_irq, g_dma, g_dsp;
static uint8_t g_running;
static uint8_t g_old_mask, g_old_mask2;
static void (__interrupt __far *g_old_isr)();

static const uint8_t g_page_port[4] = { 0x87, 0x83, 0x81, 0x82 };

static int dsp_write(uint8_t value)
{
    uint16_t tries = 0xFFFF;

    while (inp(g_base + 0xC) & 0x80) {
        if (--tries == 0) return 0;
    }
    outp(g_base + 0xC, value);
    return 1;
}

static int dsp_read(uint8_t *value)
{
    uint16_t tries = 2000;

    while (!(inp(g_base + 0xE) & 0x80)) {
        if (--tries == 0) return 0;
    }
    *value = (uint8_t)inp(g_base + 0xA);
    return 1;
}

static int dsp_reset(void)
{
    uint8_t i, answer = 0;

    outp(g_base + 6, 1);
    for (i = 0; i < 20; i++) inp(g_base + 6);
    outp(g_base + 6, 0);
    return dsp_read(&answer) && answer == 0xAA;
}

/* Without auto-init, DSP 1.x plays one block per command. The DMA controller
 * repeats the buffer by itself in all cases. */
static void single_block(void)
{
    dsp_write(0x14);
    dsp_write((uint8_t)(BUFFER_BYTES - 1));
    dsp_write((uint8_t)((BUFFER_BYTES - 1) >> 8));
}

static void __interrupt __far pcm_isr(void)
{
    inp(g_base + 0xE);
    if (g_dsp < 2) single_block();
    if (g_irq > 7) outp(0xA0, 0x20);
    outp(0x20, 0x20);
}

static void read_settings(void)
{
    const char *text = getenv("BLASTER");

    g_base = 0x220;
    g_irq = 7;
    g_dma = 1;
    if (!text) return;
    while (*text) {
        char name = *text++;
        if (name == 'A' || name == 'a') {
            g_base = (uint16_t)strtoul(text, 0, 16);
        } else if (name == 'I' || name == 'i') {
            g_irq = (uint8_t)atoi(text);
        } else if (name == 'D' || name == 'd') {
            g_dma = (uint8_t)atoi(text);
        }
        while (*text && *text != ' ') text++;
        while (*text == ' ') text++;
    }
}

static int allocate(void)
{
    uint32_t address;

    /* Twice the size: one half never crosses a 64 KB boundary. */
    if (_dos_allocmem(BUFFER_BYTES * 2 / 16, &g_block)) return 0;
    address = (uint32_t)g_block << 4;
    if ((address & 0xFFFF) > 0x10000UL - BUFFER_BYTES) {
        address = (address + 0xFFFF) & 0xFFFF0000UL;
    } else {
        unsigned most;                  /* the second half is not needed */
        _dos_setblock(BUFFER_BYTES / 16, g_block, &most);
    }
    g_buffer = (uint8_t __far *)MK_FP((uint16_t)(address >> 4), 0);
    retro_pcm_fill(g_buffer, SILENCE, BUFFER_BYTES);
    return 1;
}

static void start_dma(void)
{
    uint32_t address = (uint32_t)FP_SEG(g_buffer) << 4;

    _disable();
    outp(0x0A, 4 | g_dma);
    outp(0x0C, 0);
    outp(0x0B, 0x58 | g_dma);       /* single transfers, repeat, to card */
    outp(g_dma * 2, (uint8_t)address);
    outp(g_dma * 2, (uint8_t)(address >> 8));
    outp(g_page_port[g_dma], (uint8_t)(address >> 16));
    outp(g_dma * 2 + 1, (uint8_t)(BUFFER_BYTES - 1));
    outp(g_dma * 2 + 1, (uint8_t)((BUFFER_BYTES - 1) >> 8));
    outp(0x0A, g_dma);
    _enable();
}

static void start_card(void)
{
    dsp_write(0xD1);                /* speaker on */
    if (g_dsp >= 4) {
        dsp_write(0x41);
        dsp_write((uint8_t)(RETRO_PCM_RATE >> 8));
        dsp_write((uint8_t)RETRO_PCM_RATE);
        dsp_write(0xC6);
        dsp_write(0x00);            /* mono, unsigned */
        dsp_write((uint8_t)(BUFFER_BYTES - 1));
        dsp_write((uint8_t)((BUFFER_BYTES - 1) >> 8));
        return;
    }
    dsp_write(0x40);
    dsp_write((uint8_t)(256 - 1000000UL / RETRO_PCM_RATE));
    if (g_dsp >= 2) {
        dsp_write(0x48);
        dsp_write((uint8_t)(BUFFER_BYTES - 1));
        dsp_write((uint8_t)((BUFFER_BYTES - 1) >> 8));
        dsp_write(0x1C);
    } else {
        single_block();
    }
}

int retro_pcm_init(void)
{
    uint8_t vector;

    if (g_running) return 1;
    read_settings();
    if (g_dma > 3 || g_dma == 2 || g_irq > 15 || g_irq < 2) return 0;
    if (!dsp_reset()) return 0;
    dsp_write(0xE1);
    if (!dsp_read(&g_dsp) || !dsp_read(&vector)) return 0;
    if (!allocate()) return 0;

    vector = g_irq < 8 ? 0x08 + g_irq : 0x68 + g_irq;
    g_old_isr = _dos_getvect(vector);
    _dos_setvect(vector, pcm_isr);
    g_old_mask = (uint8_t)inp(0x21);
    if (g_irq < 8) {
        outp(0x21, g_old_mask & ~(1 << g_irq));
    } else {
        g_old_mask2 = (uint8_t)inp(0xA1);
        outp(0xA1, g_old_mask2 & ~(1 << (g_irq - 8)));
        outp(0x21, g_old_mask & ~4);
    }
    start_dma();
    start_card();
    g_written = LEAD_BYTES;
    g_running = 1;
    return 1;
}

void retro_pcm_shutdown(void)
{
    if (!g_running) return;
    g_running = 0;
    dsp_reset();
    dsp_write(0xD3);
    outp(0x0A, 4 | g_dma);
    outp(0x21, g_old_mask);
    if (g_irq > 7) outp(0xA1, g_old_mask2);
    _dos_setvect(g_irq < 8 ? 0x08 + g_irq : 0x68 + g_irq, g_old_isr);
    _dos_freemem(g_block);
}

void retro_pcm_play(const uint8_t __far *samples, uint16_t length,
                    uint8_t priority)
{
    voice_t *voice = g_voices, *v = g_voices;
    uint8_t i;

    if (!g_running) return;
    for (i = 0; i < RETRO_PCM_VOICES; i++, v++) {
        if (!v->left) {
            voice = v;
            break;
        }
        if (v->priority < voice->priority) voice = v;
    }
    if (voice->left && voice->priority > priority) return;
    voice->next = samples;
    voice->left = length & ~3U;
    voice->priority = priority;
}

/* Bytes the DMA controller has read from the buffer. */
static uint16_t dma_position(void)
{
    uint8_t port = g_dma * 2 + 1;
    uint16_t left, again;

    _disable();
    outp(0x0C, 0);
    do {                            /* the count may change between bytes */
        left = inp(port);
        left |= (uint16_t)inp(port) << 8;
        again = inp(port);
        again |= (uint16_t)inp(port) << 8;
    } while (left - again > 4);
    _enable();
    return (BUFFER_BYTES - 1 - again) & (BUFFER_BYTES - 1);
}

static void mix(uint8_t __far *dest, uint16_t bytes)
{
    voice_t *v = g_voices;
    uint8_t i;

    retro_pcm_fill(dest, SILENCE, bytes);
    for (i = 0; i < RETRO_PCM_VOICES; i++, v++) {
        uint16_t part = v->left < bytes ? v->left : bytes;
        if (!part) continue;
        retro_pcm_add(dest, v->next, part);
        v->next += part;
        v->left -= part;
    }
}

void retro_pcm_update(void)
{
    uint16_t position, target, ahead;

    if (!g_running) return;
    position = dma_position();
    target = (position + LEAD_BYTES) & (BUFFER_BYTES - 4);
    ahead = (target - g_written) & (BUFFER_BYTES - 1);
    if (ahead > BUFFER_BYTES / 2) {
        /* Either already far enough, or so late that the card has passed. */
        if (((g_written - position) & (BUFFER_BYTES - 1)) < BUFFER_BYTES / 2)
            return;
        g_written = position & (BUFFER_BYTES - 4);
        ahead = LEAD_BYTES;
    }
    if (g_written + ahead > BUFFER_BYTES) {
        uint16_t first = BUFFER_BYTES - g_written;
        mix(g_buffer + g_written, first);
        g_written = 0;
        ahead -= first;
    }
    if (ahead) mix(g_buffer + g_written, ahead);
    g_written = (g_written + ahead) & (BUFFER_BYTES - 1);
}

void retro_pcm_silence(void)
{
    uint8_t i;

    if (!g_running) return;
    for (i = 0; i < RETRO_PCM_VOICES; i++) g_voices[i].left = 0;
    retro_pcm_fill(g_buffer, SILENCE, BUFFER_BYTES);
}
