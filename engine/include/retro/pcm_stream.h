/**
 * @file pcm_stream.h
 * @brief Light Sound Blaster sound effects with a steady cost per frame
 *
 * Three voices of 8-bit samples at one fixed rate, 11025 Hz. The program calls
 * retro_pcm_update() once per frame, and that mixes about 160 samples just
 * ahead of the DMA position. Nothing is mixed in an interrupt, so a frame
 * never pays for a whole buffer at once. Mixing is one 32-bit addition per
 * four samples and voice, without volume or clipping: that work belongs in the
 * tool that makes the samples.
 *
 * Samples are unsigned bytes from 0 to 2 * RETRO_PCM_CENTER, and silence is
 * RETRO_PCM_CENTER. Three of them can then never overflow. Lengths are
 * multiples of 4, and a sample must not cross a 64 KB segment end.
 */

#ifndef RETRO_PCM_STREAM_H
#define RETRO_PCM_STREAM_H

#include <stdint.h>

#define RETRO_PCM_RATE    11025U
#define RETRO_PCM_VOICES  3
#define RETRO_PCM_CENTER  42

/**
 * Find a card, from the BLASTER variable or at port 220h, and start it.
 * @return 1, or 0 when there is none. All other calls are then harmless.
 */
int retro_pcm_init(void);
void retro_pcm_shutdown(void);

/**
 * Start a sample. It takes a free voice, or else the one with the lowest
 * priority, unless that is higher than the priority of the new sample.
 */
void retro_pcm_play(const uint8_t __far *samples, uint16_t length,
                    uint8_t priority);

/** Mix up to a fixed time ahead of the card. Call it once per frame. */
void retro_pcm_update(void);

/** Stop all samples now. The card repeats its buffer for ever, so call this
 *  before a time without updates, such as while a file is loaded. */
void retro_pcm_silence(void);

/* dest = value, and dest += samples - RETRO_PCM_CENTER, four at a time. */
void retro_pcm_fill(uint8_t __far *dest, uint8_t value, uint16_t bytes);
void retro_pcm_add(uint8_t __far *dest, const uint8_t __far *samples,
                   uint16_t bytes);
#ifdef __WATCOMC__
#pragma aux retro_pcm_fill parm caller [] modify [ax bx cx dx si di es]
#pragma aux retro_pcm_add parm caller [] modify [ax bx cx dx si di es]
#endif

#endif /* RETRO_PCM_STREAM_H */
