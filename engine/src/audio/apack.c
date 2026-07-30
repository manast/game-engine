/*
 * Retro Game Engine - aPLib Decompressor Implementation
 *
 * Clean-room implementation of aPLib (APACK) decompression compatible
 * with Adlib Tracker II's A2M file format versions 9-11.
 *
 * aPLib uses an LZ77-family algorithm with a bit-level encoding scheme.
 * The bitstream is read MSB-first from each tag byte.
 *
 * This implementation is based on the publicly documented aPLib format
 * specification and is not derived from any copyrighted source code.
 *
 * Command encoding:
 *   0        literal byte
 *   10       match: gamma2(offset_high), offset_low byte, gamma2(length)
 *   110      short match: 1 byte (7-bit offset, 1-bit length)
 *   111      single-byte copy with 4-bit offset
 *
 * Gamma2 encoding (Elias gamma variant):
 *   result = 1; do { result = result*2 + bit } while (next_bit == 1)
 *   Produces values >= 2
 */

#include <retro/apack.h>

/*============================================================================
 * BIT READER
 *============================================================================*/

typedef struct {
    const uint8_t   *src;       /* Source data pointer */
    uint32_t        src_size;   /* Total source bytes */
    uint32_t        src_pos;    /* Current read position */
    uint8_t         tag;        /* Current tag byte */
    uint8_t         bits_left;  /* Bits remaining in tag */
} apack_state_t;

/*
 * Read one bit from the compressed stream (MSB-first).
 * Loads a new tag byte when all bits are consumed.
 */
static int apack_getbit(apack_state_t *s)
{
    int bit;

    if (s->bits_left == 0) {
        if (s->src_pos >= s->src_size) return 0;
        s->tag = s->src[s->src_pos++];
        s->bits_left = 8;
    }

    bit = (s->tag >> 7) & 1;
    s->tag = (s->tag << 1) & 0xFF;
    s->bits_left--;

    return bit;
}

/*
 * Read a gamma2-encoded value from the bitstream.
 * Gamma2 produces values >= 2.
 */
static uint16_t apack_getgamma2(apack_state_t *s)
{
    uint16_t result = 1;

    do {
        result = (result << 1) | (uint16_t)apack_getbit(s);
    } while (apack_getbit(s));

    return result;
}

/*
 * Read the next byte from compressed data.
 */
static uint8_t apack_getbyte(apack_state_t *s)
{
    if (s->src_pos >= s->src_size) return 0;
    return s->src[s->src_pos++];
}

/*============================================================================
 * DECOMPRESSOR
 *============================================================================*/

uint32_t retro_apack_decompress(const uint8_t *src, uint8_t *dst,
                                uint32_t src_size, uint32_t dst_size)
{
    apack_state_t state;
    apack_state_t *s = &state;
    uint32_t out_pos;
    uint16_t offs, len;
    int R0;     /* Last match offset (for repeat-offset matches) */
    int LWM;    /* Last-Was-Match flag */
    uint16_t i;

    if (!src || !dst || src_size == 0 || dst_size == 0) return 0;

    /* Initialize state */
    s->src = src;
    s->src_size = src_size;
    s->src_pos = 0;
    s->tag = 0;
    s->bits_left = 0;

    R0 = -1;
    LWM = 0;
    out_pos = 0;

    /* First byte is always a literal */
    if (out_pos >= dst_size) return 0;
    dst[out_pos++] = apack_getbyte(s);

    for (;;) {
        /* AT2 APACK: no end marker; stop when output buffer is full */
        if (out_pos >= dst_size) break;

        if (apack_getbit(s)) {
            if (apack_getbit(s)) {
                if (apack_getbit(s)) {
                    /*
                     * 111: Single-byte copy with 4-bit offset.
                     * Read 4 bits for offset (0-15).
                     * If offset == 0: output a zero byte.
                     * Otherwise: copy 1 byte from (out_pos - offset).
                     */
                    offs = 0;
                    for (i = 0; i < 4; i++) {
                        offs = (offs << 1) | (uint16_t)apack_getbit(s);
                    }

                    if (out_pos >= dst_size) return out_pos;

                    if (offs != 0) {
                        if (out_pos < offs) return 0;
                        dst[out_pos] = dst[out_pos - offs];
                    } else {
                        dst[out_pos] = 0x00;
                    }
                    out_pos++;
                    LWM = 0;
                } else {
                    /*
                     * 110: Short match.
                     * Read 1 byte: offset = byte >> 1, length = 2 + (byte & 1).
                     * If byte == 0: end of stream.
                     */
                    uint8_t b = apack_getbyte(s);

                    if (b == 0) {
                        /* End of compressed data */
                        break;
                    }

                    len = 2 + (b & 1);
                    offs = (uint16_t)(b >> 1);

                    if (out_pos < offs) return 0;

                    R0 = (int)offs;

                    for (i = 0; i < len; i++) {
                        if (out_pos >= dst_size) return out_pos;
                        dst[out_pos] = dst[out_pos - offs];
                        out_pos++;
                    }

                    LWM = 1;
                }
            } else {
                /*
                 * 10: Medium/long match.
                 * Read gamma2 for offset high part.
                 * Special handling based on LWM flag.
                 */
                offs = apack_getgamma2(s);

                if ((LWM == 0) && (offs == 2)) {
                    /* Reuse previous offset (repeat match) */
                    offs = (uint16_t)R0;
                    len = apack_getgamma2(s);
                } else {
                    /* New offset - AT2 APACK always subtracts 3 */
                    offs -= 3;
                    offs <<= 8;
                    offs |= (uint16_t)apack_getbyte(s);
                    len = apack_getgamma2(s);

                    /* Length adjustments based on offset magnitude */
                    if (offs >= 32000) len++;
                    if (offs >= 1280) len++;
                    if (offs < 128) len += 2;

                    R0 = (int)offs;
                }

                if (out_pos < offs) return 0;

                for (i = 0; i < len; i++) {
                    if (out_pos >= dst_size) return out_pos;
                    dst[out_pos] = dst[out_pos - offs];
                    out_pos++;
                }

                /* AT2 APACK variant: "10" command does NOT set LWM=1.
                 * Only "110" (short match) sets LWM=1.
                 * This allows R0-repeat after "10" matches. */
            }
        } else {
            /*
             * 0: Literal byte.
             * Copy next byte directly to output.
             */
            if (out_pos >= dst_size) return out_pos;
            dst[out_pos++] = apack_getbyte(s);
            LWM = 0;
        }
    }

    return out_pos;
}

/*============================================================================
 * STREAMING DECOMPRESSOR (ring buffer + capture regions)
 *
 * For A2M B0 songdata which decompresses to ~1.1MB (mostly zeros from
 * unused macro tables). Uses a 32KB ring buffer for back-references
 * and captures only the bytes at specified offsets.
 *============================================================================*/

#include <stdlib.h>  /* malloc, free */
#include <string.h>  /* memset */

#define RING_SIZE   32768U
#define RING_MASK   0x7FFFU

/*
 * Write one byte to the ring buffer and check capture regions.
 * The cap_idx cursor advances through sorted captures sequentially.
 */
static void ring_write(uint8_t *ring, uint32_t out_pos, uint8_t byte,
                       apack_capture_t *captures, uint16_t num_captures,
                       uint16_t *cap_idx)
{
    /* Write to ring buffer */
    ring[out_pos & RING_MASK] = byte;

    /* Check if this byte falls in the current capture region */
    while (*cap_idx < num_captures &&
           out_pos >= captures[*cap_idx].src_offset + captures[*cap_idx].length) {
        (*cap_idx)++;  /* Done with this capture, advance */
    }

    if (*cap_idx < num_captures &&
        out_pos >= captures[*cap_idx].src_offset) {
        captures[*cap_idx].dst[out_pos - captures[*cap_idx].src_offset] = byte;
    }
}

uint32_t retro_apack_decompress_stream(
    const uint8_t *src, uint32_t src_size,
    uint32_t expected_size,
    apack_capture_t *captures, uint16_t num_captures)
{
    apack_state_t state;
    apack_state_t *s = &state;
    uint32_t out_pos;
    uint16_t offs, len;
    int R0;
    int LWM;
    uint16_t i;
    uint8_t *ring;
    uint16_t cap_idx;

    if (!src || src_size == 0) return 0;

    /* Allocate ring buffer */
    ring = (uint8_t *)malloc(RING_SIZE);
    if (!ring) return 0;
    memset(ring, 0, RING_SIZE);

    /* Initialize bit reader */
    s->src = src;
    s->src_size = src_size;
    s->src_pos = 0;
    s->tag = 0;
    s->bits_left = 0;

    R0 = -1;
    LWM = 0;
    out_pos = 0;
    cap_idx = 0;

    /* First byte is always a literal */
    {
        uint8_t b = apack_getbyte(s);
        ring_write(ring, out_pos, b, captures, num_captures, &cap_idx);
        out_pos++;
    }

    for (;;) {
        /* Stop when expected output size is reached */
        if (expected_size > 0 && out_pos >= expected_size) break;

        if (apack_getbit(s)) {
            if (apack_getbit(s)) {
                if (apack_getbit(s)) {
                    /* 111: Single-byte copy with 4-bit offset */
                    offs = 0;
                    for (i = 0; i < 4; i++) {
                        offs = (offs << 1) | (uint16_t)apack_getbit(s);
                    }

                    {
                        uint8_t byte;
                        if (offs != 0) {
                            if (out_pos < offs) { free(ring); return 0; }
                            byte = ring[(out_pos - offs) & RING_MASK];
                        } else {
                            byte = 0x00;
                        }
                        ring_write(ring, out_pos, byte, captures, num_captures, &cap_idx);
                        out_pos++;
                    }
                    LWM = 0;
                } else {
                    /* 110: Short match */
                    uint8_t b = apack_getbyte(s);

                    if (b == 0) {
                        /* End of compressed data */
                        break;
                    }

                    len = 2 + (b & 1);
                    offs = (uint16_t)(b >> 1);

                    if (out_pos < offs) { free(ring); return 0; }

                    R0 = (int)offs;

                    for (i = 0; i < len; i++) {
                        uint8_t byte = ring[(out_pos - offs) & RING_MASK];
                        ring_write(ring, out_pos, byte, captures, num_captures, &cap_idx);
                        out_pos++;
                    }

                    LWM = 1;
                }
            } else {
                /* 10: Medium/long match */
                offs = apack_getgamma2(s);

                if ((LWM == 0) && (offs == 2)) {
                    /* Reuse previous offset */
                    offs = (uint16_t)R0;
                    len = apack_getgamma2(s);
                } else {
                    /* New offset - AT2 APACK always subtracts 3 */
                    offs -= 3;
                    offs <<= 8;
                    offs |= (uint16_t)apack_getbyte(s);
                    len = apack_getgamma2(s);

                    /* Length adjustments based on offset magnitude */
                    if (offs >= 32000) len++;
                    if (offs >= 1280) len++;
                    if (offs < 128) len += 2;

                    R0 = (int)offs;
                }

                if (out_pos < offs) { free(ring); return 0; }

                for (i = 0; i < len; i++) {
                    uint8_t byte = ring[(out_pos - offs) & RING_MASK];
                    ring_write(ring, out_pos, byte, captures, num_captures, &cap_idx);
                    out_pos++;
                }

                /* AT2 APACK: "10" does NOT set LWM=1 */
            }
        } else {
            /* 0: Literal byte */
            uint8_t byte = apack_getbyte(s);
            ring_write(ring, out_pos, byte, captures, num_captures, &cap_idx);
            out_pos++;
            LWM = 0;
        }
    }

    free(ring);
    return out_pos;
}
