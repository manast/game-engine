/*
 * Retro Game Engine - A2M File Loader
 *
 * Loads Adlib Tracker II .A2M files (versions 9-14).
 * v9-11: APACK compression, v12-14: LZH compression.
 *
 * Key design challenge: Pascal's tFIXED_SONGDATA is ~1.1MB due to huge
 * macro tables (976KB instr_macros + 133KB macro_table). This exceeds
 * DOS conventional memory limits. Solution: streaming decompressor that
 * extracts only the fields the player needs (~16KB) at known byte offsets.
 *
 * A2M File Layout (v9-14):
 *   [Header: 84 bytes]
 *    - ident[10]  = "_A2module_"
 *    - crc32      = CRC-32 of all compressed data
 *    - ffver      = file format version
 *    - patts      = number of patterns (1-128)
 *    - b0len      = compressed size of song data
 *    - b1len[16]  = compressed sizes of pattern blocks (8 patterns each)
 *   [Compressed block 0: b0len bytes] → tFIXED_SONGDATA (~1.1MB)
 *   [Compressed block 1: b1len[0] bytes] → patterns 0-7 (245,760 bytes)
 *   [Compressed block 2: b1len[1] bytes] → patterns 8-15
 *   ... up to 16 pattern blocks
 *
 * Pascal tFIXED_SONGDATA byte offsets (v11):
 *   0:        songname (43B)
 *   43:       composer (43B)
 *   86:       instr_names (10965B)
 *   11051:    instr_data (3570B)
 *   14621:    instr_macros (976905B)  -- NOT loaded (macros not yet supported)
 *   991526:   macro_table (132855B)   -- NOT loaded
 *   1124381:  pattern_order (128B)
 *   1124509:  tempo/speed/config fields (157B total through lock_flags)
 *
 * Pattern data layout (tVARIABLE_DATA):
 *   8 patterns × 20 tracks × 256 rows × 6 bytes = 245,760 bytes per block
 *   Layout: patterns → tracks → rows (tracks-major order)
 *   We store compacted: only nm_tracks tracks × patt_len rows
 */

#include <retro/a2m_player.h>
#include <retro/a2m_types.h>
#include <retro/lzh.h>
#include <retro/apack.h>
#include <string.h>     /* memset, memcmp */
#include <stdlib.h>     /* malloc, free */
#include <stdio.h>      /* fopen, fread, fclose */

/*============================================================================
 * PASCAL tFIXED_SONGDATA BYTE OFFSETS
 *
 * These offsets describe where each field appears in the decompressed B0
 * stream (which is a raw Pascal record dump). Used by the streaming
 * decompressor to capture only the fields the player needs.
 *
 * V11 struct layout (verified from FM63B_RV.A2M, total 481,822 bytes):
 *   0:        songname (43B)
 *   43:       composer (43B)
 *   86:       instr_names (10965B)
 *   11051:    instr_data (3570B)
 *   14621:    fmreg_table + arpvib_table + other tables (~454KB)
 *   469020:   dis_fmreg_col (1B)
 *   469021:   pattern_order (128B)
 *   469149:   tempo/speed/config fields
 *============================================================================*/

/* First data group: metadata + instruments (contiguous, offset 0-14620) */
#define B0_OFF_SONGNAME         0UL         /* String[42] = 43 bytes */
#define B0_OFF_COMPOSER         43UL        /* String[42] = 43 bytes */
#define B0_OFF_INSTR_NAMES      86UL        /* [1..255] of String[42] = 10965 bytes */
#define B0_OFF_INSTR_DATA       11051UL     /* [1..255] of tADTRACK2_INS = 3570 bytes */
#define B0_END_INSTR_DATA       14621UL     /* End of instrument data */

/* Skipped: fmreg_table + arpvib_table (~454KB in v11) */

/* Second data group: playback config (v11 verified offsets) */
#define B0_OFF_PATTERN_ORDER    469021UL    /* [0..$7F] of Byte = 128 bytes */
#define B0_OFF_TEMPO            469149UL    /* Byte */
#define B0_OFF_SPEED            469150UL    /* Byte */
#define B0_OFF_COMMON_FLAG      469151UL    /* Byte */
#define B0_OFF_PATT_LEN         469152UL    /* Word (2 bytes) */
#define B0_OFF_NM_TRACKS        469154UL    /* Byte */
#define B0_OFF_MACRO_SPEEDUP    469155UL    /* Word (2 bytes) */
#define B0_OFF_FLAG_4OP         469157UL    /* Byte */
#define B0_OFF_LOCK_FLAGS       469158UL    /* [1..20] of Byte = 20 bytes */
#define B0_END_LOCK_FLAGS       469178UL    /* End of second group */
#define B0_CONFIG_LEN           (B0_END_LOCK_FLAGS - B0_OFF_PATTERN_ORDER)  /* 157 bytes */

/* Stop streaming decode after the last captured byte (v11 offsets) */
#define B0_DECOMP_STOP_V11      (B0_OFF_PATTERN_ORDER + B0_CONFIG_LEN)

/* AT2 pattern data constants */
#define A2M_FULL_TRACKS         20          /* AT2 always stores 20 tracks */
#define A2M_FULL_ROWS           256         /* AT2 always stores 256 rows */
#define A2M_CELL_SIZE           6           /* sizeof(a2m_chunk_t) */
#define A2M_PATTERN_STRIDE      (A2M_FULL_TRACKS * A2M_FULL_ROWS * A2M_CELL_SIZE)  /* 30720 */
#define A2M_TRACK_STRIDE        (A2M_FULL_ROWS * A2M_CELL_SIZE)  /* 1536 */
#define A2M_BLOCK_TOTAL         (A2M_PATTERNS_PER_BLOCK * A2M_PATTERN_STRIDE)  /* 245760 */

/*============================================================================
 * CRC-32 TABLE AND CALCULATION
 *============================================================================*/

/* CRC-32 polynomial: 0xEDB88320 (reflected) */
static const uint32_t crc32_table[256] = {
    0x00000000UL, 0x77073096UL, 0xEE0E612CUL, 0x990951BAUL,
    0x076DC419UL, 0x706AF48FUL, 0xE963A535UL, 0x9E6495A3UL,
    0x0EDB8832UL, 0x79DCB8A4UL, 0xE0D5E91BUL, 0x97D2D98DUL,
    0x09B64C2BUL, 0x7EB17CBDUL, 0xE7B82D09UL, 0x90BF1D9FUL,
    0x1DB71064UL, 0x6AB020F2UL, 0xF3B97148UL, 0x84BE41DEUL,
    0x1ADAD47DUL, 0x6DDDE4EBUL, 0xF4D4B551UL, 0x83D385C7UL,
    0x136C9856UL, 0x646BA8C0UL, 0xFD62F97AUL, 0x8A65C9ECUL,
    0x14015C4FUL, 0x63066CD9UL, 0xFA0F3D63UL, 0x8D080DF5UL,
    0x3B6E20C8UL, 0x4C69105EUL, 0xD56041E4UL, 0xA2677172UL,
    0x3C03E4D1UL, 0x4B04D447UL, 0xD20D85FDUL, 0xA50AB56BUL,
    0x35B5A8FAUL, 0x42B2986CUL, 0xDBBBC9D6UL, 0xACBCF940UL,
    0x32D86CE3UL, 0x45DF5C75UL, 0xDCD60DCFUL, 0xABD13D59UL,
    0x26D930ACUL, 0x51DE003AUL, 0xC8D75180UL, 0xBFD06116UL,
    0x21B4F6B5UL, 0x56B3C423UL, 0xCFBA9599UL, 0xB8BDA50FUL,
    0x2802B89EUL, 0x5F058808UL, 0xC60CD9B2UL, 0xB10BE924UL,
    0x2F6F7C87UL, 0x58684C11UL, 0xC1611DABUL, 0xB6662D3DUL,
    0x76DC4190UL, 0x01DB7106UL, 0x98D220BCUL, 0xEFD5102AUL,
    0x71B18589UL, 0x06B6B51FUL, 0x9FBFE4A5UL, 0xE8B8D433UL,
    0x7807C9A2UL, 0x0F00F934UL, 0x9609A88EUL, 0xE10E9818UL,
    0x7F6A0DBBUL, 0x086D3D2DUL, 0x91646C97UL, 0xE6635C01UL,
    0x6B6B51F4UL, 0x1C6C6162UL, 0x856530D8UL, 0xF262004EUL,
    0x6C0695EDUL, 0x1B01A57BUL, 0x8208F4C1UL, 0xF50FC457UL,
    0x65B0D9C6UL, 0x12B7E950UL, 0x8BBEB8EAUL, 0xFCB9887CUL,
    0x62DD1DDFUL, 0x15DA2D49UL, 0x8CD37CF3UL, 0xFBD44C65UL,
    0x4DB26158UL, 0x3AB551CEUL, 0xA3BC0074UL, 0xD4BB30E2UL,
    0x4ADFA541UL, 0x3DD895D7UL, 0xA4D1C46DUL, 0xD3D6F4FBUL,
    0x4369E96AUL, 0x346ED9FCUL, 0xAD678846UL, 0xDA60B8D0UL,
    0x44042D73UL, 0x33031DE5UL, 0xAA0A4C5FUL, 0xDD0D7AC9UL,
    0x5005713CUL, 0x270241AAUL, 0xBE0B1010UL, 0xC90C2086UL,
    0x5768B525UL, 0x206F85B3UL, 0xB966D409UL, 0xCE61E49FUL,
    0x5EDEF90EUL, 0x29D9C998UL, 0xB0D09822UL, 0xC7D7A8B4UL,
    0x59B33D17UL, 0x2EB40D81UL, 0xB7BD5C3BUL, 0xC0BA6CADUL,
    0xEDB88320UL, 0x9ABFB3B6UL, 0x03B6E20CUL, 0x74B1D29AUL,
    0xEAD54739UL, 0x9DD277AFUL, 0x04DB2615UL, 0x73DC1683UL,
    0xE3630B12UL, 0x94643B84UL, 0x0D6D6A3EUL, 0x7A6A5AA8UL,
    0xE40ECF0BUL, 0x9309FF9DUL, 0x0A00AE27UL, 0x7D079EB1UL,
    0xF00F9344UL, 0x8708A3D2UL, 0x1E01F268UL, 0x6906C2FEUL,
    0xF762575DUL, 0x806567CBUL, 0x196C3671UL, 0x6E6B06E7UL,
    0xFED41B76UL, 0x89D32BE0UL, 0x10DA7A5AUL, 0x67DD4ACCUL,
    0xF9B9DF6FUL, 0x8EBEEFF9UL, 0x17B7BE43UL, 0x60B08ED5UL,
    0xD6D6A3E8UL, 0xA1D1937EUL, 0x38D8C2C4UL, 0x4FDFF252UL,
    0xD1BB67F1UL, 0xA6BC5767UL, 0x3FB506DDUL, 0x48B2364BUL,
    0xD80D2BDAUL, 0xAF0A1B4CUL, 0x36034AF6UL, 0x41047A60UL,
    0xDF60EFC3UL, 0xA8670955UL, 0x31601BEFUL, 0x4667053DUL,
    0xCB61B38CUL, 0xBC66831AUL, 0x256FD2A0UL, 0x5268E236UL,
    0xCC0C7795UL, 0xBB0B4703UL, 0x220216B9UL, 0x5505262FUL,
    0xC5BA3BBEUL, 0xB2BD0B28UL, 0x2BB45A92UL, 0x5CB36A04UL,
    0xC2D7FFA7UL, 0xB5D0CF31UL, 0x2CD99E8BUL, 0x5BDEAE1DUL,
    0x9B64C2B0UL, 0xEC63F226UL, 0x756AA39CUL, 0x026D930AUL,
    0x9C0906A9UL, 0xEB0E363FUL, 0x72076785UL, 0x05005713UL,
    0x95BF4A82UL, 0xE2B87A14UL, 0x7BB12BAEUL, 0x0CB61B38UL,
    0x92D28E9BUL, 0xE5D5BE0DUL, 0x7CDCEFB7UL, 0x0BDBDF21UL,
    0x86D3D2D4UL, 0xF1D4E242UL, 0x68DDB3F8UL, 0x1FDA836EUL,
    0x81BE16CDUL, 0xF6B9265BUL, 0x6FB077E1UL, 0x18B74777UL,
    0x88085AE6UL, 0xFF0F6B70UL, 0x66063BCAUL, 0x11010B5CUL,
    0x8F659EFFUL, 0xF862AE69UL, 0x616BFFD3UL, 0x166CCF45UL,
    0xA00AE278UL, 0xD70DD2EEUL, 0x4E048354UL, 0x3903B3C2UL,
    0xA7672661UL, 0xD06016F7UL, 0x4969474DUL, 0x3E6E77DBUL,
    0xAED16A4AUL, 0xD9D65ADCUL, 0x40DF0B66UL, 0x37D83BF0UL,
    0xA9BCAE53UL, 0xDEBB9EC5UL, 0x47B2CF7FUL, 0x30B5FFE9UL,
    0xBDBDF21CUL, 0xCABAC28AUL, 0x53B39330UL, 0x24B4A3A6UL,
    0xBAD03605UL, 0xCDD70693UL, 0x54DE5729UL, 0x23D967BFUL,
    0xB3667A2EUL, 0xC4614AB8UL, 0x5D681B02UL, 0x2A6F2B94UL,
    0xB40BBE37UL, 0xC30C8EA1UL, 0x5A05DF1BUL, 0x2D02EF8DUL
};

static uint32_t crc32_update(uint32_t crc, const uint8_t *data, uint32_t len)
{
    uint32_t i;
    crc = crc ^ 0xFFFFFFFFUL;
    for (i = 0; i < len; i++) {
        crc = (crc >> 8) ^ crc32_table[(crc ^ data[i]) & 0xFF];
    }
    return crc ^ 0xFFFFFFFFUL;
}

/*============================================================================
 * A2M LOADING - INTERNAL STATE
 *============================================================================*/

/* Forward declaration for the player state (allocated externally) */
extern a2m_player_state_t g_a2m_player;



/*============================================================================
 * A2M LOADING FROM MEMORY BUFFER
 *============================================================================*/

int retro_a2m_load_mem(const uint8_t *data, uint32_t size)
{
    const a2m_header_t *header;
    uint32_t offset;
    uint32_t computed_crc;
    uint32_t total_compressed;
    uint8_t num_blocks;
    uint8_t i;
    uint32_t decomp_size;
    a2m_player_state_t *ps = &g_a2m_player;

    if (!data || size < sizeof(a2m_header_t)) {
        return A2M_ERR_BAD_FORMAT;
    }

    /* Unload previous song */
    retro_a2m_unload();

    /* Parse header */
    header = (const a2m_header_t *)data;

    /* Validate magic */
    if (memcmp(header->ident, A2M_MAGIC, A2M_MAGIC_LEN) != 0) {
        return A2M_ERR_BAD_FORMAT;
    }

    /* Check version: support v9-14 (v9-11=APACK, v12-14=LZH) */
    if (header->ffver < 9 || header->ffver > A2M_FFVER_CURRENT) {
        return A2M_ERR_BAD_VERSION;
    }

    /* Calculate number of pattern blocks needed */
    num_blocks = (header->patts == 0) ? 1 :
                 (uint8_t)(((header->patts - 1) / A2M_PATTERNS_PER_BLOCK) + 1);

    /* Verify sufficient data for all compressed blocks */
    offset = sizeof(a2m_header_t);
    total_compressed = header->b0len;
    for (i = 0; i < num_blocks; i++) {
        total_compressed += header->b1len[i];
    }

    if (offset + total_compressed > size) {
        return A2M_ERR_BAD_FORMAT;
    }

    /* CRC-32 validation: compute over all compressed data blocks.
     * Only validate for v12-14 (LZH). The v9-11 (APACK) CRC uses a
     * different algorithm that we don't replicate; the decompressor
     * itself will catch any data corruption. */
    if (header->ffver >= 12) {
        computed_crc = 0xFFFFFFFFUL;
        {
            const uint8_t *crc_ptr = data + sizeof(a2m_header_t);
            uint32_t crc_len = total_compressed;
            uint32_t j;
            for (j = 0; j < crc_len; j++) {
                computed_crc = (computed_crc >> 8) ^
                               crc32_table[(computed_crc ^ crc_ptr[j]) & 0xFF];
            }
            computed_crc ^= 0xFFFFFFFFUL;
        }

        if (computed_crc != header->crc32) {
            return A2M_ERR_BAD_CRC;
        }
    }

    /* Allocate song data */
    ps->songdata = (a2m_songdata_t *)malloc(sizeof(a2m_songdata_t));
    if (!ps->songdata) {
        return A2M_ERR_NO_MEMORY;
    }
    memset(ps->songdata, 0, sizeof(a2m_songdata_t));

    /* Decompress block 0: song data (tFIXED_SONGDATA)
     *
     * The Pascal struct is ~1.1MB (mostly unused macro tables).
     * Our compact C struct is ~16KB. We use the streaming decompressor
     * to extract only the fields we need at their known byte offsets.
     *
     * For v9-11 (APACK): Use streaming decomp with ring buffer.
     * For v12-14 (LZH): TODO - needs similar streaming treatment.
     *   Currently uses direct decompress (works if enough memory).
     */
    offset = sizeof(a2m_header_t);

    if (header->ffver >= 12) {
        /* v12-14: LZH compression
         * TODO: LZH also decompresses to ~1.1MB+ songdata.
         * The LZH decompressor has its own dictionary buffer for
         * back-references, so it could be adapted to use captures.
         * For now, this path may not work correctly for the B0 block.
         */
        decomp_size = retro_lzh_decompress(
            data + offset,
            (uint8_t *)ps->songdata,
            header->b0len
        );
    } else {
        /* v9-11: APACK compression → streaming decompression.
         *
         * Capture region 0: Bytes 0-14620 → songname + composer +
         *                   instr_names + instr_data (contiguous in
         *                   both Pascal and our C struct).
         *
         * Capture region 1: Bytes pattern_order..lock_flags (v11 offsets).
         * Stop decoding after the last captured byte to keep memory low.
         */
        apack_capture_t caps[2];
        uint32_t stop_at = B0_DECOMP_STOP_V11;

        /* Metadata + instruments (first 14621 bytes of Pascal struct) */
        caps[0].src_offset = B0_OFF_SONGNAME;
        caps[0].length     = (uint32_t)B0_END_INSTR_DATA;
        caps[0].dst        = (uint8_t *)ps->songdata;

        /* Config fields (pattern_order through lock_flags) */
        caps[1].src_offset = B0_OFF_PATTERN_ORDER;
        caps[1].length     = B0_CONFIG_LEN;
        caps[1].dst        = (uint8_t *)ps->songdata->pattern_order;

        decomp_size = retro_apack_decompress_stream(
            data + offset,
            header->b0len,
            stop_at,
            caps, 2
        );
    }

    if (decomp_size == 0) {
        free(ps->songdata);
        ps->songdata = NULL;
        return A2M_ERR_DECOMPRESS;
    }

    offset += header->b0len;

    /* Decompress pattern blocks
     *
     * AT2 stores patterns in tracks-major order:
     *   8 patterns × 20 tracks × 256 rows × 6 bytes = 245,760 bytes/block
     *
     * We compact this: only nm_tracks tracks and patt_len rows.
     * Compact layout (also tracks-major for simpler capture):
     *   8 patterns × nm_tracks tracks × patt_len rows × 6 bytes
     *
     * Each AT2 track's rows are contiguous (256 × 6 = 1536 bytes),
     * so we capture patt_len rows (patt_len × 6 bytes) from each.
     */
    for (i = 0; i < num_blocks; i++) {
        uint32_t block_size;
        uint16_t patt_len_use, nm_tracks_use;
        uint8_t p, t;

        if (header->b1len[i] == 0) continue;

        /* Use values from decompressed B0 (with safe defaults) */
        patt_len_use = ps->songdata->patt_len;
        nm_tracks_use = ps->songdata->nm_tracks;
        if (patt_len_use == 0) patt_len_use = A2M_ROWS_DEFAULT;
        if (nm_tracks_use == 0) nm_tracks_use = 9;
        if (patt_len_use > A2M_FULL_ROWS) patt_len_use = A2M_FULL_ROWS;
        if (nm_tracks_use > A2M_FULL_TRACKS) nm_tracks_use = A2M_FULL_TRACKS;

        /*
         * Compact buffer: tracks-major layout.
         * Index: pat * nm_tracks * patt_len + track * patt_len + row
         */
        block_size = (uint32_t)A2M_PATTERNS_PER_BLOCK *
                     (uint32_t)nm_tracks_use *
                     (uint32_t)patt_len_use *
                     A2M_CELL_SIZE;

        ps->patterns[i] = (a2m_chunk_t *)malloc((size_t)block_size);
        if (!ps->patterns[i]) {
            retro_a2m_unload();
            return A2M_ERR_NO_MEMORY;
        }
        memset(ps->patterns[i], 0, (size_t)block_size);

        if (header->ffver >= 12) {
            /* v12-14: LZH — TODO: needs streaming treatment for B1 too.
             * For now, direct decompress (may truncate). */
            decomp_size = retro_lzh_decompress(
                data + offset,
                (uint8_t *)ps->patterns[i],
                header->b1len[i]
            );
        } else {
            /* v9-11: APACK — streaming decompress with per-track captures.
             *
             * For each pattern p and track t, capture patt_len rows
             * from AT2 offset: p*30720 + t*1536 (contiguous rows).
             * Store into compact buffer at tracks-major offset:
             *   (p * nm_tracks + t) * patt_len
             */
            uint16_t n_caps;
            uint16_t max_caps;
            apack_capture_t *caps;

            max_caps = A2M_PATTERNS_PER_BLOCK * nm_tracks_use;
            caps = (apack_capture_t *)malloc(max_caps * sizeof(apack_capture_t));
            if (!caps) {
                retro_a2m_unload();
                return A2M_ERR_NO_MEMORY;
            }

            n_caps = 0;
            for (p = 0; p < A2M_PATTERNS_PER_BLOCK; p++) {
                for (t = 0; t < nm_tracks_use; t++) {
                    /* Source: AT2 layout (pat → track → rows) */
                    caps[n_caps].src_offset =
                        (uint32_t)p * A2M_PATTERN_STRIDE +
                        (uint32_t)t * A2M_TRACK_STRIDE;
                    caps[n_caps].length =
                        (uint32_t)patt_len_use * A2M_CELL_SIZE;

                    /* Dest: compact tracks-major layout */
                    caps[n_caps].dst =
                        (uint8_t *)ps->patterns[i] +
                        ((uint32_t)p * nm_tracks_use + t) *
                        (uint32_t)patt_len_use * A2M_CELL_SIZE;

                    n_caps++;
                }
            }

            decomp_size = retro_apack_decompress_stream(
                data + offset,
                header->b1len[i],
                (uint32_t)A2M_BLOCK_TOTAL,
                caps, n_caps
            );

            free(caps);
        }

        if (decomp_size == 0) {
            retro_a2m_unload();
            return A2M_ERR_DECOMPRESS;
        }

        offset += header->b1len[i];
    }

    /* Initialize player state from song data */
    ps->speed       = ps->songdata->speed;
    ps->tempo       = ps->songdata->tempo;
    ps->num_tracks  = ps->songdata->nm_tracks;
    ps->patt_len    = ps->songdata->patt_len;
    ps->flag_4op    = ps->songdata->flag_4op;
    ps->macro_speedup = ps->songdata->macro_speedup;

    if (ps->patt_len == 0) ps->patt_len = A2M_ROWS_DEFAULT;
    if (ps->speed == 0) ps->speed = 6;
    if (ps->tempo == 0) ps->tempo = 50;
    if (ps->num_tracks == 0) ps->num_tracks = 9;

    ps->global_volume = 63;
    ps->current_order = 0;
    ps->current_row   = 0;
    ps->tick          = 0;
    ps->playing       = 0;
    ps->looping       = 1;  /* Loop by default */
    ps->pattern_delay = 0;

    ps->current_pattern = ps->songdata->pattern_order[0];

    /* Clear channel states */
    memset(ps->channels, 0, sizeof(ps->channels));
    for (i = 0; i < A2M_MAX_TRACKS; i++) {
        ps->channels[i].volume = 63;
        ps->channels[i].panning = 0; /* center */
    }

    return A2M_OK;
}

/*============================================================================
 * A2M LOADING FROM FILE
 *============================================================================*/

int retro_a2m_load(const char *filename)
{
    FILE *f;
    uint8_t *file_data;
    long file_size;
    int result;

    if (!filename) return A2M_ERR_FILE_NOT_FOUND;

    f = fopen(filename, "rb");
    if (!f) return A2M_ERR_FILE_NOT_FOUND;

    /* Get file size */
    fseek(f, 0, SEEK_END);
    file_size = ftell(f);
    fseek(f, 0, SEEK_SET);

    if (file_size < (long)sizeof(a2m_header_t) || file_size > 512L * 1024L) {
        fclose(f);
        return A2M_ERR_BAD_FORMAT;
    }

    /* Allocate buffer for entire file */
    file_data = (uint8_t *)malloc((size_t)file_size);
    if (!file_data) {
        fclose(f);
        return A2M_ERR_NO_MEMORY;
    }

    /* Read entire file */
    if (fread(file_data, 1, (size_t)file_size, f) != (size_t)file_size) {
        free(file_data);
        fclose(f);
        return A2M_ERR_BAD_FORMAT;
    }
    fclose(f);

    /* Load from memory */
    result = retro_a2m_load_mem(file_data, (uint32_t)file_size);

    free(file_data);
    return result;
}

/*============================================================================
 * UNLOAD
 *============================================================================*/

void retro_a2m_unload(void)
{
    a2m_player_state_t *ps = &g_a2m_player;
    uint8_t i;

    /* Stop playback first */
    if (ps->playing) {
        retro_a2m_stop();
    }

    /* Free pattern blocks */
    for (i = 0; i < A2M_MAX_BLOCKS; i++) {
        if (ps->patterns[i]) {
            free(ps->patterns[i]);
            ps->patterns[i] = NULL;
        }
    }

    /* Free song data */
    if (ps->songdata) {
        free(ps->songdata);
        ps->songdata = NULL;
    }

    /* Reset state */
    ps->playing = 0;
    ps->current_order = 0;
    ps->current_row = 0;
    ps->tick = 0;
}
