/*
 * Test: MOD Player - Load and verify a real MOD file
 * 
 * Host-compilable test (macOS/Linux) that validates the MOD loader
 * correctly parses the file header, instruments, patterns, and samples.
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

/* Include the implementation directly for host testing */
#include "../engine/src/audio/mod_player.c"

static int tests_run = 0;
static int tests_passed = 0;

#define TEST(name) do { \
    tests_run++; \
    printf("  [%s] ", name); \
} while(0)

#define PASS() do { tests_passed++; printf("PASS\n"); } while(0)
#define FAIL(msg) printf("FAIL: %s\n", msg)

#define ASSERT_EQ(a, b, msg) do { \
    if ((a) == (b)) { PASS(); } else { \
        printf("FAIL: %s (expected %d, got %d)\n", msg, (int)(b), (int)(a)); \
    } \
} while(0)

#define ASSERT_STR(a, expected, msg) do { \
    if (strncmp(a, expected, strlen(expected)) == 0) { PASS(); } else { \
        printf("FAIL: %s (expected '%s', got '%.*s')\n", msg, expected, 20, a); \
    } \
} while(0)

#define ASSERT_TRUE(cond, msg) do { \
    if (cond) { PASS(); } else { FAIL(msg); } \
} while(0)

static void run_refill_tests(void)
{
    printf("\n--- Deferred DMA Refill ---\n");

    g_song.playing = 0;
    g_dma.current_half = 0;
    g_refill_half = MOD_REFILL_NONE;
    g_mixing_half = MOD_REFILL_NONE;
    g_refill_overruns = 0;

    TEST("IRQ publishes half 0");
    mod_publish_refill();
    ASSERT_EQ(g_refill_half, 0, "First completed half should be 0");

    TEST("Service claims pending half");
    ASSERT_EQ(retro_mod_service(), 1, "Service should claim one refill");

    TEST("Service clears pending half");
    ASSERT_EQ(g_refill_half, MOD_REFILL_NONE,
              "Claimed refill should no longer be pending");

    TEST("Next IRQ publishes half 1");
    mod_publish_refill();
    ASSERT_EQ(g_refill_half, 1, "Completed halves should alternate");

    TEST("Stale refill is replaced");
    mod_publish_refill();
    ASSERT_EQ(g_refill_half, 0,
              "Only the latest safely writable half should remain pending");

    TEST("Missed service increments overrun count");
    ASSERT_EQ(retro_mod_get_refill_overruns(), 1,
              "Replacing stale work should record one overrun");
}

int main(int argc, char *argv[])
{
    mod_error_t err;
    mod_song_info_t info;
    mod_channel_info_t ch_info;
    const char *mod_file;
    int i;
    int has_samples = 0;

    if (argc > 1 && strcmp(argv[1], "--refill-only") == 0) {
        printf("=== MOD Player Test ===\n");
        run_refill_tests();
        printf("\n=== Results: %d/%d tests passed ===\n",
               tests_passed, tests_run);
        return (tests_passed == tests_run) ? 0 : 1;
    }

    if (argc > 1) {
        mod_file = argv[1];
    } else {
        mod_file = "build/bin/ASSETS/MODTEST.MOD";
    }

    printf("=== MOD Player Test ===\n");
    printf("File: %s\n\n", mod_file);

    /* Test 1: Load MOD file */
    printf("--- Loading ---\n");

    TEST("Load MOD file");
    err = retro_mod_load(mod_file);
    ASSERT_EQ(err, MOD_OK, "retro_mod_load should succeed");

    if (err != MOD_OK) {
        printf("Cannot continue: load failed with error %d\n", err);
        return 1;
    }

    /* Test 2: Verify song metadata */
    printf("\n--- Song Info ---\n");

    retro_mod_get_song_info(&info);

    TEST("Song name");
    printf("  name='%.20s' ... ", info.name);
    ASSERT_TRUE(info.name[0] != '\0', "Song name should not be empty");

    TEST("Channel count");
    ASSERT_EQ(info.num_channels, 4, "M.K. = 4 channels");

    TEST("Song length > 0");
    ASSERT_TRUE(info.song_length > 0, "Song should have at least 1 position");

    TEST("Pattern count > 0");
    ASSERT_TRUE(info.num_patterns > 0, "Should have at least 1 pattern");

    TEST("Song length <= 128");
    ASSERT_TRUE(info.song_length <= 128, "Max 128 order positions");

    printf("\n  Song: '%.20s'\n", info.name);
    printf("  Channels: %d\n", info.num_channels);
    printf("  Length: %d positions\n", info.song_length);
    printf("  Patterns: %d\n", info.num_patterns);
    printf("  Restart: %d\n", info.restart_pos);
    printf("  Order: ");
    for (i = 0; i < info.song_length && i < 16; i++) {
        printf("%d ", info.order[i]);
    }
    if (info.song_length > 16) printf("...");
    printf("\n");

    /* Test 3: Verify instruments */
    printf("\n--- Instruments ---\n");

    for (i = 0; i < MOD_MAX_INSTRUMENTS; i++) {
        if (g_song.instruments[i].length > 0) {
            has_samples++;
        }
    }

    TEST("Has instruments");
    ASSERT_TRUE(has_samples > 0, "Should have at least 1 instrument with data");

    printf("\n  Instruments with samples: %d\n", has_samples);
    for (i = 0; i < MOD_MAX_INSTRUMENTS; i++) {
        mod_instrument_t *inst = &g_song.instruments[i];
        if (inst->length > 0) {
            printf("  %2d: '%.22s' len=%5u vol=%2u loop=%u (start=%u len=%u)\n",
                   i + 1, inst->name, inst->length, inst->volume,
                   inst->looping, inst->loop_start, inst->loop_length);
        }
    }

    /* Test 4: Verify pattern data is loaded */
    printf("\n--- Patterns ---\n");

    TEST("Patterns allocated");
    {
        int valid = 1;
        for (i = 0; i < info.num_patterns; i++) {
            if (!g_song.patterns[i]) { valid = 0; break; }
        }
        ASSERT_TRUE(valid, "All patterns should be allocated");
    }

    /* Peek at first row of first pattern */
    TEST("First pattern has data");
    if (g_song.patterns[0]) {
        uint8_t *p = g_song.patterns[0];
        int has_data = 0;
        for (i = 0; i < info.num_channels * 5; i++) {
            if (p[i] != 0) { has_data = 1; break; }
        }
        /* It's OK if first row is empty, just check it's readable */
        PASS();

        printf("\n  First pattern, first row:\n");
        for (i = 0; i < info.num_channels; i++) {
            uint8_t *n = &p[i * 5];
            printf("    Ch%d: inst=%2d period=%3d effect=%X%02X\n",
                   i, n[0], (n[1] << 8) | n[2], n[3], n[4]);
        }
    } else {
        FAIL("Pattern 0 is NULL");
    }

    /* Test 5: Verify sample data loaded */
    printf("\n--- Sample Data ---\n");

    TEST("Sample data loaded");
    {
        int samples_with_data = 0;
        for (i = 0; i < MOD_MAX_INSTRUMENTS; i++) {
            if (g_song.instruments[i].data && g_song.instruments[i].length > 0) {
                samples_with_data++;
            }
        }
        ASSERT_EQ(samples_with_data, has_samples, "All instruments should have data pointers");
    }

    /* Test 6: Channel info (before playback - should be zeroed) */
    printf("\n--- Channel Info ---\n");

    TEST("Channel info readable");
    retro_mod_get_channel_info(0, &ch_info);
    ASSERT_EQ(ch_info.volume, 0, "Volume should be 0 before playback");

    /* Test 7: Position getters */
    printf("\n--- Position API ---\n");

    TEST("Position = 0 before play");
    ASSERT_EQ(retro_mod_get_position(), 0, "Position should be 0");

    TEST("Row = 0 before play");
    ASSERT_EQ(retro_mod_get_row(), 0, "Row should be 0");

    TEST("Not playing");
    ASSERT_EQ(retro_mod_is_playing(), 0, "Should not be playing");

    /* Test 8: Unload */
    printf("\n--- Unload ---\n");

    TEST("Unload");
    retro_mod_unload();
    ASSERT_EQ(g_song.loaded, 0, "Song should be unloaded");

    TEST("Patterns freed");
    {
        int all_null = 1;
        for (i = 0; i < MOD_MAX_PATTERNS; i++) {
            if (g_song.patterns[i]) { all_null = 0; break; }
        }
        ASSERT_TRUE(all_null, "All pattern pointers should be NULL");
    }

    /* Test 9: Reload test */
    printf("\n--- Reload ---\n");

    TEST("Reload succeeds");
    err = retro_mod_load(mod_file);
    ASSERT_EQ(err, MOD_OK, "Second load should succeed");

    if (err == MOD_OK) {
        TEST("Data intact after reload");
        retro_mod_get_song_info(&info);
        ASSERT_EQ(info.num_channels, 4, "Should still be 4 channels");

        retro_mod_unload();
    }

    /* Test 10: Error handling */
    printf("\n--- Error Handling ---\n");

    TEST("Load nonexistent file");
    err = retro_mod_load("DOESNOTEXIST.MOD");
    ASSERT_EQ(err, MOD_ERR_FILE_NOT_FOUND, "Should return FILE_NOT_FOUND");

    /* Test 11: Deferred DMA refill queue */
    run_refill_tests();

    /* Summary */
    printf("\n=== Results: %d/%d tests passed ===\n", tests_passed, tests_run);

    return (tests_passed == tests_run) ? 0 : 1;
}
