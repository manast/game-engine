/*
 * Retro Game Engine - LZH Decompressor for A2M Files
 *
 * Clean-room implementation of Lempel-Ziv-Huffman decompression
 * compatible with Adlib Tracker II's LZH format.
 *
 * Algorithm: LZH (Lempel-Ziv with Huffman coding)
 *   - Sliding window dictionary (8KB default, 16KB ultra mode)
 *   - Adaptive Huffman trees for character and pointer coding
 *   - Used by A2M file format versions 12-14
 *
 * Format of compressed data:
 *   Byte 0: Ultra flag (0 = 8KB dictionary, non-zero = 16KB dictionary)
 *   Bytes 1-4: Unpacked size (32-bit little-endian)
 *   Bytes 5+: Compressed bitstream
 */
#ifndef RETRO_LZH_H
#define RETRO_LZH_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Decompress LZH-compressed data (AT2 format).
 *
 * @param src       Pointer to compressed data (includes ultra flag + size header)
 * @param dst       Pointer to output buffer (must be large enough)
 * @param src_size  Size of compressed data in bytes
 * @return          Number of bytes decompressed, or 0 on error
 */
uint32_t retro_lzh_decompress(const uint8_t *src, uint8_t *dst,
                              uint32_t src_size);

#ifdef __cplusplus
}
#endif

#endif /* RETRO_LZH_H */
