/*
 * test_a2m_loader.c - Unit tests for A2M file loader
 *
 * Tests loading Adlib Tracker II v9-11 (APACK) and v12-14 (LZH) files.
 * Validates header parsing, streaming decompression, field extraction,
 * and pattern block decoding.
 *
 * The test file FM63B_RV.A2M is a v11 file (APACK compression) with:
 *   - 8 patterns
 *   - b0len = 661 bytes (songdata, decompresses to ~1.1MB)
 *   - b1len[0] = 3411 bytes (patterns 0-7, decompresses to 245,760 bytes)
 *
 * Compile and run (host):
 *   cc -o build/tests/test_a2m_loader \
 *      tests/test_a2m_loader.c \
 *      engine/src/audio/a2m_loader.c \
 *      engine/src/audio/apack.c \
 *      engine/src/audio/lzh.c \
 *      -Iengine/include -DTEST_HOST && build/tests/test_a2m_loader
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

/* Include types and loader API */
#include "retro/a2m_types.h"
#include "retro/a2m_player.h"
#include "retro/apack.h"

/*============================================================================
 * TEST FRAMEWORK
 *============================================================================*/

static int tests_passed = 0;
static int tests_failed = 0;

#define TEST(name) static void test_##name(void)
#define RUN_TEST(name) do { \
    printf("  %-55s", #name); \
    test_##name(); \
    printf(" [PASS]\n"); \
    tests_passed++; \
} while(0)

#define ASSERT(cond) do { \
    if (!(cond)) { \
        printf(" [FAIL]\n    Assertion failed: %s (line %d)\n", #cond, __LINE__); \
        tests_failed++; \
        return; \
    } \
} while(0)

#define ASSERT_EQ(a, b) do { \
    if ((a) != (b)) { \
        printf(" [FAIL]\n    Expected %d, got %d (line %d)\n", (int)(b), (int)(a), __LINE__); \
        tests_failed++; \
        return; \
    } \
} while(0)

#define ASSERT_EQ_U32(a, b) do { \
    if ((a) != (b)) { \
        printf(" [FAIL]\n    Expected %u, got %u (line %d)\n", (unsigned)(b), (unsigned)(a), __LINE__); \
        tests_failed++; \
        return; \
    } \
} while(0)

#define ASSERT_STR_NONEMPTY(s) do { \
    if ((s)[0] == '\0') { \
        printf(" [FAIL]\n    Expected non-empty string (line %d)\n", __LINE__); \
        tests_failed++; \
        return; \
    } \
} while(0)

#define ASSERT_STREQ(a, b) do { \
    if (strcmp((a), (b)) != 0) { \
        printf(" [FAIL]\n    Expected \"%s\", got \"%s\" (line %d)\n", (b), (a), __LINE__); \
        tests_failed++; \
        return; \
    } \
} while(0)

/*============================================================================
 * STUBS - provide symbols the loader needs from the player
 *============================================================================*/

/* Global player state - the loader writes into this */
a2m_player_state_t g_a2m_player;

/* Stub: retro_a2m_stop() - called by retro_a2m_unload() */
void retro_a2m_stop(void)
{
    g_a2m_player.playing = 0;
}

/* Stub: inp/outp for DOS port I/O (not used in loader, but OPL header may need) */
#ifdef TEST_HOST
/* No stubs needed - loader doesn't include opl.c */
#endif

/*============================================================================
 * TEST FILE PATH
 *============================================================================*/

static const char *g_test_file = "build/bin/ASSETS/FM63B_RV.A2M";

/* Load test file into memory buffer */
static uint8_t *load_test_file(uint32_t *out_size)
{
    FILE *f = fopen(g_test_file, "rb");
    if (!f) {
        printf("\n    ERROR: Cannot open test file: %s\n", g_test_file);
        printf("    Run the tests from the game-engine root directory.\n");
        *out_size = 0;
        return NULL;
    }

    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);

    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) {
        fclose(f);
        *out_size = 0;
        return NULL;
    }

    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        *out_size = 0;
        return NULL;
    }

    fclose(f);
    *out_size = (uint32_t)sz;
    return buf;
}

/*============================================================================
 * HEADER PARSING TESTS
 *============================================================================*/

TEST(header_magic_valid)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);

    /* First 10 bytes should be "_A2module_" */
    ASSERT(memcmp(data, "_A2module_", 10) == 0);

    free(data);
}

TEST(header_version_is_11)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);

    const a2m_header_t *hdr = (const a2m_header_t *)data;
    ASSERT_EQ(hdr->ffver, 11);

    free(data);
}

TEST(header_patts_is_8)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);

    const a2m_header_t *hdr = (const a2m_header_t *)data;
    ASSERT_EQ(hdr->patts, 8);

    free(data);
}

TEST(header_b0len_nonzero)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);

    const a2m_header_t *hdr = (const a2m_header_t *)data;
    ASSERT(hdr->b0len > 0);
    ASSERT(hdr->b0len < size);  /* b0len must be less than total file size */

    free(data);
}

TEST(header_b1len_block0_nonzero)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);

    const a2m_header_t *hdr = (const a2m_header_t *)data;
    ASSERT(hdr->b1len[0] > 0);

    free(data);
}

TEST(header_total_compressed_fits_file)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);

    const a2m_header_t *hdr = (const a2m_header_t *)data;
    uint32_t total = sizeof(a2m_header_t) + hdr->b0len + hdr->b1len[0];
    ASSERT(total <= size);

    free(data);
}

/*============================================================================
 * LOADER TESTS - retro_a2m_load_mem()
 *============================================================================*/

TEST(load_mem_returns_ok)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);

    int result = retro_a2m_load_mem(data, size);
    ASSERT_EQ(result, A2M_OK);

    retro_a2m_unload();
    free(data);
}

TEST(load_mem_bad_magic_fails)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);

    /* Corrupt magic */
    data[0] = 'X';
    int result = retro_a2m_load_mem(data, size);
    ASSERT_EQ(result, A2M_ERR_BAD_FORMAT);

    free(data);
}

TEST(load_mem_truncated_fails)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);

    /* Pass only header, no compressed data */
    int result = retro_a2m_load_mem(data, sizeof(a2m_header_t));
    ASSERT_EQ(result, A2M_ERR_BAD_FORMAT);

    free(data);
}

TEST(load_mem_null_fails)
{
    int result = retro_a2m_load_mem(NULL, 100);
    ASSERT_EQ(result, A2M_ERR_BAD_FORMAT);
}

TEST(load_mem_zero_size_fails)
{
    uint8_t dummy = 0;
    int result = retro_a2m_load_mem(&dummy, 0);
    ASSERT_EQ(result, A2M_ERR_BAD_FORMAT);
}

/*============================================================================
 * SONGDATA FIELD EXTRACTION TESTS
 *
 * After loading, validate that the streaming decompressor correctly
 * captured fields from the Pascal tFIXED_SONGDATA layout.
 *============================================================================*/

TEST(songdata_allocated)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);
    ASSERT_EQ(retro_a2m_load_mem(data, size), A2M_OK);

    ASSERT(g_a2m_player.songdata != NULL);

    retro_a2m_unload();
    free(data);
}

TEST(songdata_tempo_nonzero)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);
    ASSERT_EQ(retro_a2m_load_mem(data, size), A2M_OK);

    /* Player stores tempo from songdata */
    ASSERT(g_a2m_player.tempo > 0);
    ASSERT(g_a2m_player.tempo <= 255);

    retro_a2m_unload();
    free(data);
}

TEST(songdata_speed_nonzero)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);
    ASSERT_EQ(retro_a2m_load_mem(data, size), A2M_OK);

    ASSERT(g_a2m_player.speed > 0);
    ASSERT(g_a2m_player.speed <= 31);

    retro_a2m_unload();
    free(data);
}

TEST(songdata_num_tracks_valid)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);
    ASSERT_EQ(retro_a2m_load_mem(data, size), A2M_OK);

    /* FM63B should use 9 tracks (OPL2) */
    ASSERT(g_a2m_player.num_tracks >= 1);
    ASSERT(g_a2m_player.num_tracks <= 20);

    retro_a2m_unload();
    free(data);
}

TEST(songdata_patt_len_valid)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);
    ASSERT_EQ(retro_a2m_load_mem(data, size), A2M_OK);

    /* Pattern length should be 1-256 */
    ASSERT(g_a2m_player.patt_len >= 1);
    ASSERT(g_a2m_player.patt_len <= 256);

    retro_a2m_unload();
    free(data);
}

TEST(songdata_pattern_order_has_entries)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);
    ASSERT_EQ(retro_a2m_load_mem(data, size), A2M_OK);

    /* First pattern order entry should reference a valid pattern (0-7) */
    ASSERT(g_a2m_player.songdata->pattern_order[0] < 128);

    retro_a2m_unload();
    free(data);
}

TEST(songdata_instruments_have_data)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);
    ASSERT_EQ(retro_a2m_load_mem(data, size), A2M_OK);

    /*
     * At least one instrument should have non-zero FM data.
     * An FM63B song uses FM instruments, so at least instrument 0
     * should have something.
     */
    int has_instrument = 0;
    for (int i = 0; i < A2M_MAX_INSTRUMENTS; i++) {
        const a2m_instrument_t *ins = &g_a2m_player.songdata->instr_data[i];
        if (ins->fm_data.feedback_fm != 0 ||
            ins->fm_data.ksl_volume_car != 0 ||
            ins->fm_data.attack_decay_mod != 0 ||
            ins->fm_data.attack_decay_car != 0) {
            has_instrument = 1;
            break;
        }
    }
    ASSERT(has_instrument);

    retro_a2m_unload();
    free(data);
}

TEST(songdata_songname_present)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);
    ASSERT_EQ(retro_a2m_load_mem(data, size), A2M_OK);

    /*
     * Pascal String[42]: first byte is length, followed by up to 42 chars.
     * The song should have a name with length > 0.
     */
    uint8_t name_len = (uint8_t)g_a2m_player.songdata->songname[0];
    ASSERT(name_len > 0);
    ASSERT(name_len <= 42);

    retro_a2m_unload();
    free(data);
}

/*============================================================================
 * PATTERN DATA TESTS
 *============================================================================*/

TEST(patterns_block0_allocated)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);
    ASSERT_EQ(retro_a2m_load_mem(data, size), A2M_OK);

    /* Block 0 should be allocated (contains patterns 0-7) */
    ASSERT(g_a2m_player.patterns[0] != NULL);

    retro_a2m_unload();
    free(data);
}

TEST(patterns_block1_null)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);
    ASSERT_EQ(retro_a2m_load_mem(data, size), A2M_OK);

    /* Only 8 patterns → 1 block. Block 1 should be NULL */
    ASSERT(g_a2m_player.patterns[1] == NULL);

    retro_a2m_unload();
    free(data);
}

TEST(patterns_have_note_data)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);
    ASSERT_EQ(retro_a2m_load_mem(data, size), A2M_OK);

    /*
     * Scan pattern 0 for any non-empty cells.
     * An FM63B song should have notes in at least some rows.
     *
     * Pattern data is in tracks-major order:
     *   index = track * patt_len + row
     */
    int has_notes = 0;
    uint16_t patt_len = g_a2m_player.patt_len;
    uint8_t nm_tracks = g_a2m_player.num_tracks;
    a2m_chunk_t *block = g_a2m_player.patterns[0];

    for (uint8_t t = 0; t < nm_tracks && !has_notes; t++) {
        for (uint16_t r = 0; r < patt_len && !has_notes; r++) {
            uint32_t idx = (uint32_t)t * patt_len + r;
            if (block[idx].note != 0 || block[idx].instr_def != 0) {
                has_notes = 1;
            }
        }
    }
    ASSERT(has_notes);

    retro_a2m_unload();
    free(data);
}

TEST(patterns_no_invalid_notes)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);
    ASSERT_EQ(retro_a2m_load_mem(data, size), A2M_OK);

    /*
     * All notes should be valid: 0 (none), 1-97 (note), or 0xFF (key-off).
     * Notes 98-254 are invalid.
     */
    uint16_t patt_len = g_a2m_player.patt_len;
    uint8_t nm_tracks = g_a2m_player.num_tracks;
    a2m_chunk_t *block = g_a2m_player.patterns[0];

    for (uint8_t t = 0; t < nm_tracks; t++) {
        for (uint16_t r = 0; r < patt_len; r++) {
            uint32_t idx = (uint32_t)t * patt_len + r;
            uint8_t note = block[idx].note;
            ASSERT(note <= A2M_NOTE_MAX || note == A2M_NOTE_KEYOFF);
        }
    }

    retro_a2m_unload();
    free(data);
}

TEST(patterns_instruments_in_range)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);
    ASSERT_EQ(retro_a2m_load_mem(data, size), A2M_OK);

    /* Instrument numbers should be 0 (none) or 1-255 */
    uint16_t patt_len = g_a2m_player.patt_len;
    uint8_t nm_tracks = g_a2m_player.num_tracks;
    a2m_chunk_t *block = g_a2m_player.patterns[0];

    int has_instr = 0;
    for (uint8_t t = 0; t < nm_tracks; t++) {
        for (uint16_t r = 0; r < patt_len; r++) {
            uint32_t idx = (uint32_t)t * patt_len + r;
            if (block[idx].instr_def != 0) {
                has_instr = 1;
                /* Instrument should be ≤ 255 (always true for uint8_t) */
            }
        }
    }
    ASSERT(has_instr);  /* Song should reference at least one instrument */

    retro_a2m_unload();
    free(data);
}

/*============================================================================
 * PLAYER STATE INITIALIZATION TESTS
 *============================================================================*/

TEST(player_state_initialized)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);
    ASSERT_EQ(retro_a2m_load_mem(data, size), A2M_OK);

    ASSERT_EQ(g_a2m_player.current_order, 0);
    ASSERT_EQ(g_a2m_player.current_row, 0);
    ASSERT_EQ(g_a2m_player.tick, 0);
    ASSERT_EQ(g_a2m_player.playing, 0);
    ASSERT_EQ(g_a2m_player.looping, 1);
    ASSERT_EQ(g_a2m_player.global_volume, 63);

    retro_a2m_unload();
    free(data);
}

TEST(unload_frees_everything)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);
    ASSERT_EQ(retro_a2m_load_mem(data, size), A2M_OK);

    retro_a2m_unload();

    ASSERT(g_a2m_player.songdata == NULL);
    ASSERT(g_a2m_player.patterns[0] == NULL);
    ASSERT_EQ(g_a2m_player.playing, 0);

    free(data);
}

TEST(double_load_unloads_first)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);

    /* Load twice - second load should cleanly replace the first */
    ASSERT_EQ(retro_a2m_load_mem(data, size), A2M_OK);
    ASSERT_EQ(retro_a2m_load_mem(data, size), A2M_OK);

    ASSERT(g_a2m_player.songdata != NULL);
    ASSERT(g_a2m_player.patterns[0] != NULL);

    retro_a2m_unload();
    free(data);
}

/*============================================================================
 * LOAD FROM FILE TEST
 *============================================================================*/

TEST(load_from_file_works)
{
    int result = retro_a2m_load(g_test_file);
    ASSERT_EQ(result, A2M_OK);

    ASSERT(g_a2m_player.songdata != NULL);
    ASSERT(g_a2m_player.patterns[0] != NULL);
    ASSERT(g_a2m_player.tempo > 0);
    ASSERT(g_a2m_player.speed > 0);

    retro_a2m_unload();
}

TEST(load_nonexistent_file_fails)
{
    int result = retro_a2m_load("NONEXISTENT.A2M");
    ASSERT_EQ(result, A2M_ERR_FILE_NOT_FOUND);
}

/*============================================================================
 * STREAMING DECOMPRESSOR TESTS (via apack.h API)
 *============================================================================*/

TEST(apack_streaming_captures_correctly)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);

    /* Parse header manually */
    const a2m_header_t *hdr = (const a2m_header_t *)data;
    ASSERT_EQ(hdr->ffver, 11);

    /*
     * Decompress B0 with one small capture to verify streaming works.
     * Capture the first 43 bytes (songname field).
     */
    uint8_t songname_buf[43];
    memset(songname_buf, 0xCC, 43);  /* Fill with sentinel */

    apack_capture_t cap;
    cap.src_offset = 0;
    cap.length = 43;
    cap.dst = songname_buf;

    const uint8_t *b0_data = data + sizeof(a2m_header_t);
    uint32_t result = retro_apack_decompress_stream(
        b0_data, hdr->b0len, 1137182UL, &cap, 1);

    /* Should decompress the full stream (size varies by file) */
    ASSERT(result > 0);

    /* Songname should have been captured (first byte is Pascal string length) */
    uint8_t name_len = songname_buf[0];
    ASSERT(name_len > 0);
    ASSERT(name_len <= 42);

    /* Should NOT be the sentinel value */
    ASSERT(songname_buf[1] != 0xCC);

    free(data);
}

/*============================================================================
 * CONSISTENCY TESTS
 *============================================================================*/

TEST(current_pattern_matches_order)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);
    ASSERT_EQ(retro_a2m_load_mem(data, size), A2M_OK);

    /* After loading, current_pattern should match pattern_order[0] */
    ASSERT_EQ(g_a2m_player.current_pattern,
              g_a2m_player.songdata->pattern_order[0]);

    retro_a2m_unload();
    free(data);
}

TEST(all_referenced_patterns_exist)
{
    uint32_t size;
    uint8_t *data = load_test_file(&size);
    ASSERT(data != NULL);
    ASSERT_EQ(retro_a2m_load_mem(data, size), A2M_OK);

    /* Check that all pattern_order entries reference loaded patterns */
    for (int i = 0; i < A2M_MAX_ORDER; i++) {
        uint8_t pat = g_a2m_player.songdata->pattern_order[i];
        if (pat == 0xFF) break;  /* End marker */
        if (pat >= A2M_MAX_PATTERNS) continue;

        uint8_t block = pat / A2M_PATTERNS_PER_BLOCK;
        ASSERT(g_a2m_player.patterns[block] != NULL);
    }

    retro_a2m_unload();
    free(data);
}

/*============================================================================
 * MAIN
 *============================================================================*/

int main(int argc, char *argv[])
{
    /* Allow overriding the test file path */
    if (argc > 1) {
        g_test_file = argv[1];
    }

    printf("\n");
    printf("===== A2M Loader Unit Tests =====\n");
    printf("Test file: %s\n\n", g_test_file);

    /* Header parsing */
    printf("Header parsing:\n");
    RUN_TEST(header_magic_valid);
    RUN_TEST(header_version_is_11);
    RUN_TEST(header_patts_is_8);
    RUN_TEST(header_b0len_nonzero);
    RUN_TEST(header_b1len_block0_nonzero);
    RUN_TEST(header_total_compressed_fits_file);
    printf("\n");

    /* Loader basics */
    printf("Loader basics:\n");
    RUN_TEST(load_mem_returns_ok);
    RUN_TEST(load_mem_bad_magic_fails);
    RUN_TEST(load_mem_truncated_fails);
    RUN_TEST(load_mem_null_fails);
    RUN_TEST(load_mem_zero_size_fails);
    printf("\n");

    /* Songdata field extraction */
    printf("Songdata extraction:\n");
    RUN_TEST(songdata_allocated);
    RUN_TEST(songdata_tempo_nonzero);
    RUN_TEST(songdata_speed_nonzero);
    RUN_TEST(songdata_num_tracks_valid);
    RUN_TEST(songdata_patt_len_valid);
    RUN_TEST(songdata_pattern_order_has_entries);
    RUN_TEST(songdata_instruments_have_data);
    RUN_TEST(songdata_songname_present);
    printf("\n");

    /* Pattern data */
    printf("Pattern data:\n");
    RUN_TEST(patterns_block0_allocated);
    RUN_TEST(patterns_block1_null);
    RUN_TEST(patterns_have_note_data);
    RUN_TEST(patterns_no_invalid_notes);
    RUN_TEST(patterns_instruments_in_range);
    printf("\n");

    /* Player state */
    printf("Player state:\n");
    RUN_TEST(player_state_initialized);
    RUN_TEST(unload_frees_everything);
    RUN_TEST(double_load_unloads_first);
    printf("\n");

    /* File loading */
    printf("File loading:\n");
    RUN_TEST(load_from_file_works);
    RUN_TEST(load_nonexistent_file_fails);
    printf("\n");

    /* Streaming decompressor */
    printf("Streaming decompressor:\n");
    RUN_TEST(apack_streaming_captures_correctly);
    printf("\n");

    /* Consistency */
    printf("Consistency:\n");
    RUN_TEST(current_pattern_matches_order);
    RUN_TEST(all_referenced_patterns_exist);
    printf("\n");

    /* Summary */
    printf("=================================\n");
    printf("Passed: %d  Failed: %d  Total: %d\n",
           tests_passed, tests_failed, tests_passed + tests_failed);
    printf("=================================\n\n");

    return tests_failed > 0 ? 1 : 0;
}
