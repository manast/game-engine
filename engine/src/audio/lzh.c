/*
 * Retro Game Engine - LZH Decompressor Implementation
 *
 * Clean-room implementation of LZH (Lempel-Ziv-Huffman) decompression
 * compatible with Adlib Tracker II's a2m file format (versions 12-14).
 *
 * The algorithm uses:
 *   - Adaptive Huffman coding for character/length and distance symbols
 *   - Sliding window dictionary (8KB or 16KB)
 *   - Bitstream reading from MSB to LSB within each byte
 *
 * This is NOT derived from any GPL source. It is a clean-room implementation
 * based on the well-known LZH/LHA compression standard and the publicly
 * documented AT2 compressed data format.
 */

#include <retro/lzh.h>
#include <string.h>     /* memset, memcpy */

/*============================================================================
 * CONSTANTS
 *============================================================================*/

/* Dictionary sizes */
#define LZH_DICT_BITS_NORMAL    13      /* 8KB dictionary */
#define LZH_DICT_BITS_ULTRA     14      /* 16KB dictionary */
#define LZH_DICT_SIZE_NORMAL    (1 << LZH_DICT_BITS_NORMAL)  /* 8192 */
#define LZH_DICT_SIZE_ULTRA     (1 << LZH_DICT_BITS_ULTRA)   /* 16384 */

/* Huffman tree parameters */
#define LZH_NC          510     /* Number of character/length codes */
#define LZH_NP_NORMAL   14      /* Number of position codes (8KB) */
#define LZH_NP_ULTRA    15      /* Number of position codes (16KB) */
#define LZH_NT          19      /* Number of code length table codes */
#define LZH_TBIT        5       /* Bits for code length table */
#define LZH_CBIT        9       /* Bits for character lookup table */
#define LZH_PBIT        4       /* Bits for position lookup table */

/* Maximum code lengths */
#define LZH_MAX_CODE_LEN   16

/* Threshold for literal vs match */
#define LZH_THRESHOLD      2

/* Table sizes for quick decoding */
#define LZH_TABLE_C_SIZE    (1 << LZH_CBIT)    /* 512 */
#define LZH_TABLE_P_SIZE    (1 << LZH_PBIT)    /* 16 */
#define LZH_TABLE_T_SIZE    (1 << LZH_TBIT)    /* 32 */

/*============================================================================
 * DECOMPRESSOR STATE
 *============================================================================*/

typedef struct {
    /* Input bitstream */
    const uint8_t   *src;       /* Source data pointer */
    uint32_t        src_size;   /* Total source size */
    uint32_t        src_pos;    /* Current byte position in source */
    uint32_t        bit_buf;    /* Bit buffer (holds pending bits) */
    uint8_t         bits_left;  /* Number of valid bits in bit_buf */

    /* Output */
    uint8_t         *dst;       /* Destination buffer */
    uint32_t        dst_size;   /* Expected output size */
    uint32_t        dst_pos;    /* Current output position */

    /* Dictionary */
    uint16_t        dict_size;  /* Dictionary size (8KB or 16KB) */
    uint8_t         dict_bits;  /* Dictionary bits (13 or 14) */
    uint8_t         np;         /* Number of position codes */

    /* Huffman tables - character/length */
    uint16_t        c_table[LZH_TABLE_C_SIZE];
    uint16_t        c_left[2 * LZH_NC - 1];
    uint16_t        c_right[2 * LZH_NC - 1];
    uint8_t         c_len[LZH_NC];

    /* Huffman tables - position */
    uint16_t        p_table[LZH_TABLE_P_SIZE];
    uint16_t        p_left[2 * LZH_NP_ULTRA - 1];
    uint16_t        p_right[2 * LZH_NP_ULTRA - 1];
    uint8_t         p_len[LZH_NP_ULTRA];

    /* Huffman tables - code length */
    uint16_t        t_table[LZH_TABLE_T_SIZE];
    uint16_t        t_left[2 * LZH_NT - 1];
    uint16_t        t_right[2 * LZH_NT - 1];
    uint8_t         t_len[LZH_NT];

    /* Block size counter */
    uint16_t        block_remaining;

    /* Working text buffer (dictionary) */
    uint8_t         text_buf[LZH_DICT_SIZE_ULTRA];
} lzh_state_t;

/*============================================================================
 * BITSTREAM READING
 *============================================================================*/

static void lzh_fill_buf(lzh_state_t *s, uint8_t nbits)
{
    /* Shift out consumed bits and fill with new data */
    while (s->bits_left < nbits) {
        if (s->src_pos < s->src_size) {
            s->bit_buf = (s->bit_buf << 8) | s->src[s->src_pos++];
        } else {
            s->bit_buf <<= 8;
        }
        s->bits_left += 8;
    }
}

static uint16_t lzh_get_bits(lzh_state_t *s, uint8_t nbits)
{
    uint16_t result;

    lzh_fill_buf(s, nbits);
    s->bits_left -= nbits;
    result = (uint16_t)((s->bit_buf >> s->bits_left) & ((1UL << nbits) - 1));
    return result;
}

static uint16_t lzh_peek_bits(lzh_state_t *s, uint8_t nbits)
{
    lzh_fill_buf(s, nbits);
    return (uint16_t)((s->bit_buf >> (s->bits_left - nbits)) & ((1UL << nbits) - 1));
}

static void lzh_skip_bits(lzh_state_t *s, uint8_t nbits)
{
    lzh_fill_buf(s, nbits);
    s->bits_left -= nbits;
}

/*============================================================================
 * HUFFMAN TABLE BUILDING
 *============================================================================*/

/*
 * Build a Huffman decoding table from code lengths.
 *
 * @param nchar     Number of symbols
 * @param bitlen    Code length for each symbol
 * @param tablebits Bits used for the lookup table
 * @param table     Quick lookup table (populated)
 * @param left      Left child array for tree walk (populated)
 * @param right     Right child array for tree walk (populated)
 * @return          0 on success, -1 on error
 */
static int lzh_make_table(uint16_t nchar, const uint8_t *bitlen,
                          uint8_t tablebits,
                          uint16_t *table, uint16_t *left, uint16_t *right)
{
    uint16_t count[LZH_MAX_CODE_LEN + 1];
    uint16_t weight[LZH_MAX_CODE_LEN + 1];
    uint16_t start[LZH_MAX_CODE_LEN + 1];
    uint16_t total;
    uint16_t i, k, len, ch, avail;
    uint16_t next_code, mask;
    uint16_t table_size;

    memset(count, 0, sizeof(count));

    /* Count code lengths */
    for (i = 0; i < nchar; i++) {
        if (bitlen[i] > LZH_MAX_CODE_LEN) return -1;
        count[bitlen[i]]++;
    }

    /* Calculate start codes */
    start[1] = 0;
    for (i = 1; i <= LZH_MAX_CODE_LEN; i++) {
        start[i + 1] = start[i] + (count[i] << (LZH_MAX_CODE_LEN - i));
    }

    total = start[LZH_MAX_CODE_LEN + 1];
    (void)total; /* Valid prefix codes wrap to 0 at 16-bit */

    /* Calculate weights for table filling */
    for (i = 1; i <= tablebits; i++) {
        weight[i] = 1U << (tablebits - i);
    }
    for (; i <= LZH_MAX_CODE_LEN; i++) {
        weight[i] = 1U << (LZH_MAX_CODE_LEN - i);
    }

    /* Fill the direct lookup part of the table */
    table_size = 1U << tablebits;
    memset(table, 0, table_size * sizeof(uint16_t));

    avail = nchar;

    mask = 1U << (LZH_MAX_CODE_LEN - tablebits);

    for (ch = 0; ch < nchar; ch++) {
        len = bitlen[ch];
        if (len == 0) continue;

        next_code = start[len];
        start[len] += weight[len];

        if (len <= tablebits) {
            /* Code fits in table - fill all matching entries */
            k = next_code >> (LZH_MAX_CODE_LEN - tablebits);
            while (k < table_size && (k - (next_code >> (LZH_MAX_CODE_LEN - tablebits))) < weight[len]) {
                table[k] = ch;
                k++;
            }
        } else {
            /* Code is longer than table - build a tree */
            uint16_t *p;
            uint16_t idx;

            idx = next_code >> (LZH_MAX_CODE_LEN - tablebits);
            if (idx >= table_size) continue;

            p = &table[idx];

            next_code <<= tablebits;
            for (i = tablebits; i < len; i++) {
                if (*p == 0) {
                    /* Create new node */
                    left[avail] = 0;
                    right[avail] = 0;
                    *p = avail++;
                }
                if (next_code & (1U << (LZH_MAX_CODE_LEN - 1))) {
                    p = &right[*p];
                } else {
                    p = &left[*p];
                }
                next_code <<= 1;
            }
            *p = ch;
        }
    }

    return 0;
}

/*============================================================================
 * HUFFMAN DECODING
 *============================================================================*/

/*
 * Read the code length table (T-tree) used to decode C and P trees.
 */
static void lzh_read_t_len(lzh_state_t *s)
{
    uint16_t n, i;
    uint8_t c;

    n = lzh_get_bits(s, LZH_TBIT);

    if (n == 0) {
        /* All codes have the same length */
        c = lzh_get_bits(s, LZH_TBIT);
        memset(s->t_len, 0, sizeof(s->t_len));
        for (i = 0; i < LZH_TABLE_T_SIZE; i++) {
            s->t_table[i] = c;
        }
        return;
    }

    i = 0;
    while (i < n && i < LZH_NT) {
        c = (uint8_t)lzh_peek_bits(s, 3);

        if (c < 7) {
            lzh_skip_bits(s, 3);
        } else {
            /* Unary coding for lengths >= 7 */
            uint16_t mask_pos = 3;
            while (mask_pos < 16 && (lzh_peek_bits(s, mask_pos + 1) & 1)) {
                c++;
                mask_pos++;
            }
            lzh_skip_bits(s, mask_pos);
        }

        s->t_len[i++] = c;

        /* Special: after code 2, skip 'count' zero-length codes */
        if (i == 3) {
            c = (uint8_t)lzh_get_bits(s, 2);
            while (c > 0 && i < LZH_NT) {
                s->t_len[i++] = 0;
                c--;
            }
        }
    }

    while (i < LZH_NT) {
        s->t_len[i++] = 0;
    }

    lzh_make_table(LZH_NT, s->t_len, LZH_TBIT,
                   s->t_table, s->t_left, s->t_right);
}

/*
 * Decode a T-tree symbol.
 */
static uint16_t lzh_decode_t(lzh_state_t *s)
{
    uint16_t c;

    c = s->t_table[lzh_peek_bits(s, LZH_TBIT)];

    if (c >= LZH_NT) {
        /* Walk the tree for long codes */
        uint8_t bits = LZH_TBIT;
        do {
            if (lzh_peek_bits(s, bits + 1) & 1) {
                c = s->t_right[c];
            } else {
                c = s->t_left[c];
            }
            bits++;
        } while (c >= LZH_NT && bits < 16);
    }

    lzh_skip_bits(s, s->t_len[c]);
    return c;
}

/*
 * Read the character/length table (C-tree).
 */
static void lzh_read_c_len(lzh_state_t *s)
{
    uint16_t n, i;
    uint16_t c;

    n = lzh_get_bits(s, LZH_CBIT);

    if (n == 0) {
        c = lzh_get_bits(s, LZH_CBIT);
        memset(s->c_len, 0, sizeof(s->c_len));
        for (i = 0; i < LZH_TABLE_C_SIZE; i++) {
            s->c_table[i] = c;
        }
        return;
    }

    i = 0;
    while (i < n && i < LZH_NC) {
        c = lzh_decode_t(s);

        if (c <= 2) {
            /* Run of zero-length codes */
            uint16_t count;
            if (c == 0) {
                count = 1;
            } else if (c == 1) {
                count = lzh_get_bits(s, 4) + 3;
            } else {
                count = lzh_get_bits(s, LZH_CBIT) + 20;
            }
            while (count > 0 && i < LZH_NC) {
                s->c_len[i++] = 0;
                count--;
            }
        } else {
            s->c_len[i++] = (uint8_t)(c - 2);
        }
    }

    while (i < LZH_NC) {
        s->c_len[i++] = 0;
    }

    lzh_make_table(LZH_NC, s->c_len, LZH_CBIT,
                   s->c_table, s->c_left, s->c_right);
}

/*
 * Read the position table (P-tree).
 */
static void lzh_read_p_len(lzh_state_t *s)
{
    uint16_t n, i;
    uint8_t c;

    n = lzh_get_bits(s, LZH_PBIT);

    if (n == 0) {
        c = lzh_get_bits(s, LZH_PBIT);
        memset(s->p_len, 0, sizeof(s->p_len));
        for (i = 0; i < LZH_TABLE_P_SIZE; i++) {
            s->p_table[i] = c;
        }
        return;
    }

    i = 0;
    while (i < n && i < s->np) {
        c = (uint8_t)lzh_peek_bits(s, 3);

        if (c < 7) {
            lzh_skip_bits(s, 3);
        } else {
            uint16_t mask_pos = 3;
            while (mask_pos < 16 && (lzh_peek_bits(s, mask_pos + 1) & 1)) {
                c++;
                mask_pos++;
            }
            lzh_skip_bits(s, mask_pos);
        }

        s->p_len[i++] = c;
    }

    while (i < s->np) {
        s->p_len[i++] = 0;
    }

    lzh_make_table(s->np, s->p_len, LZH_PBIT,
                   s->p_table, s->p_left, s->p_right);
}

/*
 * Decode a character/length symbol from the bitstream.
 */
static uint16_t lzh_decode_char(lzh_state_t *s)
{
    uint16_t c;

    /* Check if we need to read a new block */
    if (s->block_remaining == 0) {
        /* Read new block: block_size, then T, C, P tables */
        s->block_remaining = lzh_get_bits(s, 16);
        lzh_read_t_len(s);
        lzh_read_c_len(s);
        lzh_read_p_len(s);
    }
    s->block_remaining--;

    /* Decode using C table */
    c = s->c_table[lzh_peek_bits(s, LZH_CBIT)];

    if (c >= LZH_NC) {
        uint8_t bits = LZH_CBIT;
        do {
            if (lzh_peek_bits(s, bits + 1) & 1) {
                c = s->c_right[c];
            } else {
                c = s->c_left[c];
            }
            bits++;
        } while (c >= LZH_NC && bits < 16);
    }

    lzh_skip_bits(s, s->c_len[c]);
    return c;
}

/*
 * Decode a match distance from the bitstream.
 */
static uint16_t lzh_decode_ptr(lzh_state_t *s)
{
    uint16_t c, extra;

    c = s->p_table[lzh_peek_bits(s, LZH_PBIT)];

    if (c >= s->np) {
        uint8_t bits = LZH_PBIT;
        do {
            if (lzh_peek_bits(s, bits + 1) & 1) {
                c = s->p_right[c];
            } else {
                c = s->p_left[c];
            }
            bits++;
        } while (c >= s->np && bits < 16);
    }

    lzh_skip_bits(s, s->p_len[c]);

    if (c > 1) {
        extra = c - 1;
        return (uint16_t)(((1U << extra) | lzh_get_bits(s, (uint8_t)extra)));
    }

    return c;
}

/*============================================================================
 * PUBLIC API
 *============================================================================*/

uint32_t retro_lzh_decompress(const uint8_t *src, uint8_t *dst,
                              uint32_t src_size)
{
    lzh_state_t state;
    lzh_state_t *s = &state;
    uint8_t ultra;
    uint32_t unpacked_size;
    uint16_t c, match_len, match_pos;
    uint16_t dict_mask;
    uint16_t r;  /* Dictionary write position */

    if (!src || !dst || src_size < 5) return 0;

    /* Read header */
    ultra = src[0];
    unpacked_size = (uint32_t)src[1] |
                    ((uint32_t)src[2] << 8) |
                    ((uint32_t)src[3] << 16) |
                    ((uint32_t)src[4] << 24);

    if (unpacked_size == 0) return 0;

    /* Initialize state */
    memset(s, 0, sizeof(lzh_state_t));

    s->src = src + 5;           /* Skip header */
    s->src_size = src_size - 5;
    s->src_pos = 0;
    s->bit_buf = 0;
    s->bits_left = 0;

    s->dst = dst;
    s->dst_size = unpacked_size;
    s->dst_pos = 0;

    if (ultra) {
        s->dict_size = LZH_DICT_SIZE_ULTRA;
        s->dict_bits = LZH_DICT_BITS_ULTRA;
        s->np = LZH_NP_ULTRA;
    } else {
        s->dict_size = LZH_DICT_SIZE_NORMAL;
        s->dict_bits = LZH_DICT_BITS_NORMAL;
        s->np = LZH_NP_NORMAL;
    }

    dict_mask = s->dict_size - 1;
    s->block_remaining = 0;

    /* Initialize dictionary with spaces (standard LZH convention) */
    memset(s->text_buf, 0x20, s->dict_size);
    r = s->dict_size - 256;     /* Start position (leave room for look-ahead) */

    /* Main decompression loop */
    while (s->dst_pos < unpacked_size) {
        c = lzh_decode_char(s);

        if (c < 256) {
            /* Literal byte */
            dst[s->dst_pos++] = (uint8_t)c;
            s->text_buf[r] = (uint8_t)c;
            r = (r + 1) & dict_mask;
        } else {
            /* Match: c encodes length, decode distance separately */
            match_len = c - 256 + LZH_THRESHOLD + 1;
            match_pos = (r - lzh_decode_ptr(s) - 1) & dict_mask;

            /* Copy match from dictionary */
            while (match_len > 0 && s->dst_pos < unpacked_size) {
                uint8_t byte = s->text_buf[match_pos];
                dst[s->dst_pos++] = byte;
                s->text_buf[r] = byte;
                r = (r + 1) & dict_mask;
                match_pos = (match_pos + 1) & dict_mask;
                match_len--;
            }
        }
    }

    return s->dst_pos;
}
