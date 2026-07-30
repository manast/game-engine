/*
 * Retro Game Engine - aPLib Decompressor for A2M Files
 *
 * Clean-room implementation of aPLib decompression (APACK format)
 * compatible with Adlib Tracker II's A2M file format versions 9-11.
 *
 * aPLib is an LZ-based compression format by Joergen Ibsen.
 * The compressed blocks in A2M v9-11 are raw aPLib bitstreams
 * (no size header — the decompressor stops at the end-of-stream marker).
 *
 * AT2 APACK variant (differs from standard aPLib):
 *   - Bit reading is MSB-first (not LSB-first)
 *   - Always subtracts 3 from gamma2 offset (not LWM-dependent)
 *   - "10" command does NOT set LWM=1 (only "110" sets it)
 *   - End-of-stream: "110" command with byte==0
 *
 * Bit encoding:
 *   0        - literal byte follows
 *   10       - medium/long match (gamma2 offset + gamma2 length)
 *   110      - short match (1 byte: offset<<1 | length_bit)
 *   111      - single-byte copy (4-bit offset)
 */
#ifndef RETRO_APACK_H
#define RETRO_APACK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Decompress aPLib/APACK-compressed data into a flat buffer.
 *
 * Requires dst buffer to be at least as large as decompressed output.
 * For A2M Pattern blocks (B1) where output <= 64KB, use this directly.
 *
 * @param src       Pointer to raw aPLib compressed data
 * @param dst       Pointer to output buffer (must be large enough)
 * @param src_size  Size of compressed data in bytes
 * @param dst_size  Size of output buffer in bytes
 * @return          Number of bytes decompressed, or 0 on error
 */
uint32_t retro_apack_decompress(const uint8_t *src, uint8_t *dst,
                                uint32_t src_size, uint32_t dst_size);

/*============================================================================
 * STREAMING DECOMPRESSOR - for outputs larger than available memory
 *============================================================================*/

/**
 * Capture region: specifies a byte range to extract from the
 * decompressed stream without allocating the full output buffer.
 *
 * Regions must be sorted by src_offset (ascending) and
 * must not overlap.
 */
typedef struct {
    uint32_t src_offset;    /**< Start offset in decompressed output stream */
    uint32_t length;        /**< Number of bytes to capture */
    uint8_t *dst;           /**< Destination buffer (caller-allocated) */
} apack_capture_t;

/**
 * Streaming APACK decompressor using a ring buffer.
 *
 * Decompresses the full stream but only stores bytes that fall within
 * the specified capture regions. Back-references use a 32KB ring buffer
 * (sufficient for typical A2M data where large offsets reference zeros).
 *
 * Use this for A2M B0 (songdata) which decompresses to ~1.1MB but
 * contains only ~15KB of useful data for the player.
 *
 * @param src             Compressed data
 * @param src_size        Size of compressed data
 * @param expected_size   Expected total decompressed size (0 = unknown)
 * @param captures        Array of capture regions (sorted by src_offset!)
 * @param num_captures    Number of capture regions
 * @return                Total bytes decompressed, or 0 on error
 */
uint32_t retro_apack_decompress_stream(
    const uint8_t *src, uint32_t src_size,
    uint32_t expected_size,
    apack_capture_t *captures, uint16_t num_captures);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_APACK_H */
