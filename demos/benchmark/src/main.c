/*
 * Retro Engine Benchmark Suite
 * 
 * Measures cycle counts for various blitter operations.
 * Uses the 8254 PIT (Programmable Interval Timer) for timing.
 * 
 * PIT Channel 0 runs at 1.193182 MHz (1193182 Hz)
 * Each tick = ~0.838 microseconds
 * 
 * To convert ticks to cycles on different CPUs:
 * - 8088 4.77MHz:  cycles = ticks * 4
 * - 286 8MHz:      cycles = ticks * 6.7
 * - 386 33MHz:     cycles = ticks * 27.7
 * - 486 66MHz:     cycles = ticks * 55.3
 */

#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <stdio.h>
#include <string.h>

#include "retro/vga.h"
#include "retro/sprite_blitter.h"
#include "retro/font.h"

/* ===== PIT TIMER ===== */

#define PIT_FREQ        1193182UL   /* PIT frequency in Hz */
#define PIT_CHANNEL_0   0x40
#define PIT_COMMAND     0x43

/*
 * Latch and read the current PIT counter value.
 * Returns 16-bit countdown value (counts DOWN from 65535).
 */
static uint16_t read_pit(void)
{
    uint16_t count;
    
    /* Latch channel 0 (command 0x00) */
    outp(PIT_COMMAND, 0x00);
    
    /* Read low byte, then high byte */
    count = inp(PIT_CHANNEL_0);
    count |= (uint16_t)inp(PIT_CHANNEL_0) << 8;
    
    return count;
}

/*
 * Measure elapsed ticks between two PIT readings.
 * Handles 16-bit wraparound correctly.
 */
static uint16_t elapsed_ticks(uint16_t start, uint16_t end)
{
    /* PIT counts DOWN, so start > end normally */
    if (start >= end) {
        return start - end;
    } else {
        /* Wrapped around */
        return start + (65536U - end);
    }
}

/* ===== TILE SETUP ===== */

#define TILE_CACHE_BASE  0xFC00
#define TILE_DATA_SIZE   32      /* 2 bytes/row * 16 rows */
#define NUM_TILES        4
#define LOGICAL_STRIDE   42
#define TILES_X          21
#define TILES_Y          14

/* Font benchmarking */
#define FONT_CACHE_BASE  0xF800     /* 2KB below tile cache (font=1KB) */
#define FONT_HEIGHT      8
#define FONT_NUM_CHARS   128        /* ASCII 0-127 */

/* Sprite benchmarking */
#define SPRITE_CACHE_BASE  0xF000   /* 2KB below font cache */
#define SPRITE_DATA_SIZE   256      /* 4 bytes/row * 16 rows * 4 planes (interleaved) */
#define NUM_SPRITES        4
#define SPRITE_BATCH_SIZE  10       /* For batch benchmark */

static uint16_t g_tile_offsets[NUM_TILES];
static uint16_t g_sprite_offsets[NUM_SPRITES];  /* VRAM cache offsets */
static uint16_t g_font_vram_offset = 0;  /* Set after upload */

/* RAM tile data for benchmark (128 bytes per tile in opaque format) */
static uint8_t g_ram_tile[128];

/* Simple test pattern tiles */
static void setup_tiles(void)
{
    int i;
    uint16_t cache_offset = TILE_CACHE_BASE;
    
    /* Set VGA to mode 0Dh */
    retro_vga_set_mode(0x0D);
    
    for (i = 0; i < NUM_TILES; i++) {
        g_tile_offsets[i] = cache_offset;
        cache_offset += TILE_DATA_SIZE;
    }
    
    /* Fill RAM tile with test pattern */
    for (i = 0; i < 128; i++) {
        g_ram_tile[i] = (uint8_t)(i & 0xFF);
    }
    
    /* Fill tile cache with test patterns using Write Mode 1 */
    /* For benchmarking, we just need valid VRAM data - content doesn't matter */
}

/* Upload font to VRAM cache for VRAM→VRAM benchmark */
static void setup_font_cache(void)
{
    const retro_font_t *font = retro_font_get_bios_8x8();
    
    g_font_vram_offset = FONT_CACHE_BASE;
    retro_font_upload_to_vram(font->data, FONT_NUM_CHARS, FONT_HEIGHT, 
                              g_font_vram_offset);
}

/* Setup sprite cache with test patterns */
static void setup_sprite_cache(void)
{
    int i;
    uint16_t cache_offset = SPRITE_CACHE_BASE;
    uint8_t __far *vram = (uint8_t __far *)0xA0000000UL;
    int j;
    
    /* Calculate offsets for each sprite in cache */
    for (i = 0; i < NUM_SPRITES; i++) {
        g_sprite_offsets[i] = cache_offset;
        
        /* Fill sprite with test pattern (interleaved format) */
        /* Format: [mask0, pix0, mask1, pix1] × 16 rows × 4 planes */
        for (j = 0; j < SPRITE_DATA_SIZE; j++) {
            /* Alternating mask/pixel pattern - mask=0xFF means fully opaque */
            vram[cache_offset + j] = ((j & 1) == 0) ? 0xFF : (uint8_t)(i + j);
        }
        
        cache_offset += SPRITE_DATA_SIZE;
    }
}

/* ===== BENCHMARK FUNCTIONS ===== */

typedef struct {
    const char *name;
    uint32_t total_ticks;
    uint16_t iterations;
    uint16_t ops_per_iter;  /* e.g., tiles per call */
} benchmark_result_t;

#define MAX_RESULTS 32
static benchmark_result_t g_results[MAX_RESULTS];
static int g_num_results = 0;

static void add_result(const char *name, uint32_t ticks, uint16_t iters, uint16_t ops)
{
    if (g_num_results < MAX_RESULTS) {
        g_results[g_num_results].name = name;
        g_results[g_num_results].total_ticks = ticks;
        g_results[g_num_results].iterations = iters;
        g_results[g_num_results].ops_per_iter = ops;
        g_num_results++;
    }
}

/*
 * Benchmark: Individual tile_copy_16x16 calls
 */
static void bench_tile_copy_individual(uint16_t iterations)
{
    uint16_t start, end;
    uint32_t total = 0;
    uint16_t i, t;
    uint16_t dest = 0;
    
    for (i = 0; i < iterations; i++) {
        start = read_pit();
        
        /* Copy TILES_Y tiles (simulating a column) */
        for (t = 0; t < TILES_Y; t++) {
            retro_vram_tile_copy_16x16(dest, g_tile_offsets[t % NUM_TILES], 
                                        2, LOGICAL_STRIDE);
            dest += LOGICAL_STRIDE * 16;
        }
        
        end = read_pit();
        total += elapsed_ticks(start, end);
        dest = 0;  /* Reset for next iteration */
    }
    
    add_result("tile_copy_16x16 x14", total, iterations, TILES_Y);
}

/*
 * Benchmark: Batch tile_copy_column
 */
static void bench_tile_copy_column(uint16_t iterations)
{
    uint16_t start, end;
    uint32_t total = 0;
    uint16_t i;
    uint16_t tile_offsets[TILES_Y];
    uint16_t t;
    
    /* Setup tile offset array */
    for (t = 0; t < TILES_Y; t++) {
        tile_offsets[t] = g_tile_offsets[t % NUM_TILES];
    }
    
    for (i = 0; i < iterations; i++) {
        start = read_pit();
        
        retro_vram_tile_copy_column(0, tile_offsets, TILES_Y, 2, LOGICAL_STRIDE);
        
        end = read_pit();
        total += elapsed_ticks(start, end);
    }
    
    add_result("tile_copy_column x14", total, iterations, TILES_Y);
}

/*
 * Benchmark: Individual tile_copy_16x16 for a row
 */
static void bench_tile_copy_row_individual(uint16_t iterations)
{
    uint16_t start, end;
    uint32_t total = 0;
    uint16_t i, t;
    uint16_t dest;
    
    for (i = 0; i < iterations; i++) {
        dest = 0;
        start = read_pit();
        
        /* Copy TILES_X tiles (simulating a row) */
        for (t = 0; t < TILES_X; t++) {
            retro_vram_tile_copy_16x16(dest, g_tile_offsets[t % NUM_TILES], 
                                        2, LOGICAL_STRIDE);
            dest += 2;  /* Next tile column */
        }
        
        end = read_pit();
        total += elapsed_ticks(start, end);
    }
    
    add_result("tile_copy_16x16 x21", total, iterations, TILES_X);
}

/*
 * Benchmark: Batch tile_copy_row
 */
static void bench_tile_copy_row(uint16_t iterations)
{
    uint16_t start, end;
    uint32_t total = 0;
    uint16_t i;
    uint16_t tile_offsets[TILES_X];
    uint16_t t;
    
    /* Setup tile offset array */
    for (t = 0; t < TILES_X; t++) {
        tile_offsets[t] = g_tile_offsets[t % NUM_TILES];
    }
    
    for (i = 0; i < iterations; i++) {
        start = read_pit();
        
        retro_vram_tile_copy_row(0, tile_offsets, TILES_X, 2, LOGICAL_STRIDE);
        
        end = read_pit();
        total += elapsed_ticks(start, end);
    }
    
    add_result("tile_copy_row x21", total, iterations, TILES_X);
}

/*
 * Benchmark: Single tile_copy_16x16
 */
static void bench_single_tile_copy(uint16_t iterations)
{
    uint16_t start, end;
    uint32_t total = 0;
    uint16_t i;
    
    for (i = 0; i < iterations; i++) {
        start = read_pit();
        
        retro_vram_tile_copy_16x16(0, g_tile_offsets[0], 2, LOGICAL_STRIDE);
        
        end = read_pit();
        total += elapsed_ticks(start, end);
    }
    
    add_result("tile_copy_16x16 x1", total, iterations, 1);
}

/*
 * Benchmark: tile_copy_packed (optimized for src_stride=2)
 */
static void bench_single_tile_copy_packed(uint16_t iterations)
{
    uint16_t start, end;
    uint32_t total = 0;
    uint16_t i;
    
    for (i = 0; i < iterations; i++) {
        start = read_pit();
        
        retro_vram_tile_copy_packed(0, g_tile_offsets[0], LOGICAL_STRIDE);
        
        end = read_pit();
        total += elapsed_ticks(start, end);
    }
    
    add_result("tile_copy_packed x1", total, iterations, 1);
}

/*
 * Benchmark: tile_fill_16x16
 */
static void bench_tile_fill(uint16_t iterations)
{
    uint16_t start, end;
    uint32_t total = 0;
    uint16_t i;
    
    for (i = 0; i < iterations; i++) {
        start = read_pit();
        
        retro_vram_tile_fill_16x16(0, 0x0A, LOGICAL_STRIDE);  /* Green */
        
        end = read_pit();
        total += elapsed_ticks(start, end);
    }
    
    add_result("tile_fill_16x16", total, iterations, 1);
}

/*
 * Benchmark: VRAM save/restore 16x16
 */
static void bench_save_restore(uint16_t iterations)
{
    uint16_t start, end;
    uint32_t total_save = 0;
    uint32_t total_restore = 0;
    uint16_t i;
    uint16_t scratch = TILE_CACHE_BASE - 32;  /* Use space before tile cache */
    
    for (i = 0; i < iterations; i++) {
        start = read_pit();
        retro_vram_save_16x16(0, scratch);
        end = read_pit();
        total_save += elapsed_ticks(start, end);
        
        start = read_pit();
        retro_vram_restore_16x16(scratch, 0);
        end = read_pit();
        total_restore += elapsed_ticks(start, end);
    }
    
    add_result("vram_save_16x16", total_save, iterations, 1);
    add_result("vram_restore_16x16", total_restore, iterations, 1);
}

/*
 * Benchmark: Opaque tile blit - RAM to VRAM (far pointer)
 */
static void bench_tile_ram_to_vram(uint16_t iterations)
{
    uint16_t start, end;
    uint32_t total = 0;
    uint16_t i;
    
    for (i = 0; i < iterations; i++) {
        start = read_pit();
        
        retro_fast_opaque_blit_16x16(0, (const uint8_t __far *)g_ram_tile);
        
        end = read_pit();
        total += elapsed_ticks(start, end);
    }
    
    add_result("tile RAM->VRAM", total, iterations, 1);
}

/*
 * Benchmark: Opaque tile blit - VRAM to VRAM (cached)
 */
static void bench_tile_vram_to_vram(uint16_t iterations)
{
    uint16_t start, end;
    uint32_t total = 0;
    uint16_t i;
    
    for (i = 0; i < iterations; i++) {
        start = read_pit();
        
        retro_vram_opaque_blit_16x16(0, g_tile_offsets[0]);
        
        end = read_pit();
        total += elapsed_ticks(start, end);
    }
    
    add_result("tile VRAM->VRAM", total, iterations, 1);
}

/*
 * Benchmark: Font string blit - RAM to VRAM
 * Uses the standard string blitter that reads font from RAM
 */
static void bench_font_ram_to_vram(uint16_t iterations)
{
    uint16_t start, end;
    uint32_t total = 0;
    uint16_t i;
    const char *test_str = "SCORE 000000";  /* 12 characters */
    const retro_font_t *font = retro_font_get_bios_8x8();
    
    for (i = 0; i < iterations; i++) {
        start = read_pit();
        
        retro_font_blit_string_wm3(
            0,                              /* dest_offset */
            (const char __far *)test_str,
            font->data,
            FONT_HEIGHT,
            15,                             /* white */
            LOGICAL_STRIDE,
            0                               /* byte-aligned */
        );
        
        end = read_pit();
        total += elapsed_ticks(start, end);
    }
    
    add_result("font RAM->VRAM 12ch", total, iterations, 12);
}

/*
 * Benchmark: Font string blit - VRAM to VRAM
 * Uses the new string blitter that reads font from VRAM cache
 */
static void bench_font_vram_to_vram(uint16_t iterations)
{
    uint16_t start, end;
    uint32_t total = 0;
    uint16_t i;
    const char *test_str = "SCORE 000000";  /* 12 characters */
    
    for (i = 0; i < iterations; i++) {
        start = read_pit();
        
        retro_font_blit_string_wm3_vram(
            0,                              /* dest_offset */
            (const char __far *)test_str,
            g_font_vram_offset,
            FONT_HEIGHT,
            15,                             /* white */
            LOGICAL_STRIDE,
            0                               /* byte-aligned */
        );
        
        end = read_pit();
        total += elapsed_ticks(start, end);
    }
    
    add_result("font VRAM->VRAM 12ch", total, iterations, 12);
}

/*
 * Benchmark: Font string blit - RAM to VRAM (shifted)
 * Tests sub-byte alignment path
 */
static void bench_font_ram_to_vram_shifted(uint16_t iterations)
{
    uint16_t start, end;
    uint32_t total = 0;
    uint16_t i;
    const char *test_str = "SCORE 000000";
    const retro_font_t *font = retro_font_get_bios_8x8();
    
    for (i = 0; i < iterations; i++) {
        start = read_pit();
        
        retro_font_blit_string_wm3(
            0,
            (const char __far *)test_str,
            font->data,
            FONT_HEIGHT,
            15,
            LOGICAL_STRIDE,
            3                               /* 3-bit shift (not aligned) */
        );
        
        end = read_pit();
        total += elapsed_ticks(start, end);
    }
    
    add_result("font RAM->VRAM shift", total, iterations, 12);
}

/*
 * Benchmark: Font string blit - VRAM to VRAM (shifted)
 * Tests sub-byte alignment path with VRAM font cache
 */
static void bench_font_vram_to_vram_shifted(uint16_t iterations)
{
    uint16_t start, end;
    uint32_t total = 0;
    uint16_t i;
    const char *test_str = "SCORE 000000";
    
    for (i = 0; i < iterations; i++) {
        start = read_pit();
        
        retro_font_blit_string_wm3_vram(
            0,
            (const char __far *)test_str,
            g_font_vram_offset,
            FONT_HEIGHT,
            15,
            LOGICAL_STRIDE,
            3                               /* 3-bit shift (not aligned) */
        );
        
        end = read_pit();
        total += elapsed_ticks(start, end);
    }
    
    add_result("font VRAM->VRAM shift", total, iterations, 12);
}

/*
 * Benchmark: Single masked sprite blit (VRAM cached)
 */
static void bench_sprite_single(uint16_t iterations)
{
    uint16_t start, end;
    uint32_t total = 0;
    uint16_t i;
    
    for (i = 0; i < iterations; i++) {
        start = read_pit();
        
        retro_vram_masked_blit_16x16(0, g_sprite_offsets[0]);
        
        end = read_pit();
        total += elapsed_ticks(start, end);
    }
    
    add_result("sprite_masked x1", total, iterations, 1);
}

/*
 * Benchmark: Multiple sprites called individually (4 plane switches each)
 */
static void bench_sprite_individual(uint16_t iterations)
{
    uint16_t start, end;
    uint32_t total = 0;
    uint16_t i, s;
    
    for (i = 0; i < iterations; i++) {
        start = read_pit();
        
        /* Render SPRITE_BATCH_SIZE sprites individually */
        for (s = 0; s < SPRITE_BATCH_SIZE; s++) {
            uint16_t dest = (s % 5) * 2 + ((s / 5) * LOGICAL_STRIDE * 16);
            retro_vram_masked_blit_16x16(dest, g_sprite_offsets[s % NUM_SPRITES]);
        }
        
        end = read_pit();
        total += elapsed_ticks(start, end);
    }
    
    add_result("sprite_masked x10 ind", total, iterations, SPRITE_BATCH_SIZE);
}

/*
 * Benchmark: Batch sprite blit (only 4 plane switches total!)
 */
static void bench_sprite_batch(uint16_t iterations)
{
    uint16_t start, end;
    uint32_t total = 0;
    uint16_t i;
    uint16_t dest_offsets[SPRITE_BATCH_SIZE];
    uint16_t src_offsets[SPRITE_BATCH_SIZE];
    uint16_t s;
    
    /* Setup arrays */
    for (s = 0; s < SPRITE_BATCH_SIZE; s++) {
        dest_offsets[s] = (s % 5) * 2 + ((s / 5) * LOGICAL_STRIDE * 16);
        src_offsets[s] = g_sprite_offsets[s % NUM_SPRITES];
    }
    
    for (i = 0; i < iterations; i++) {
        start = read_pit();
        
        retro_vram_masked_blit_batch(
            (const uint16_t __far *)dest_offsets,
            (const uint16_t __far *)src_offsets,
            SPRITE_BATCH_SIZE,
            LOGICAL_STRIDE
        );
        
        end = read_pit();
        total += elapsed_ticks(start, end);
    }
    
    add_result("sprite_masked x10 bat", total, iterations, SPRITE_BATCH_SIZE);
}

/*
 * Benchmark: Full sprite cycle - individual calls
 * (restore + save + render for each sprite)
 */
static void bench_sprite_full_individual(uint16_t iterations)
{
    uint16_t start, end;
    uint32_t total = 0;
    uint16_t i, s;
    uint16_t dest_offsets[SPRITE_BATCH_SIZE];
    uint16_t scratch_base = SPRITE_CACHE_BASE - (SPRITE_BATCH_SIZE * 32);
    
    /* Setup positions */
    for (s = 0; s < SPRITE_BATCH_SIZE; s++) {
        dest_offsets[s] = (s % 5) * 2 + ((s / 5) * LOGICAL_STRIDE * 16);
    }
    
    for (i = 0; i < iterations; i++) {
        start = read_pit();
        
        for (s = 0; s < SPRITE_BATCH_SIZE; s++) {
            uint16_t scratch = scratch_base + (s * 32);
            uint16_t dest = dest_offsets[s];
            
            /* Full cycle per sprite: restore, save, render */
            retro_vram_restore_16x16(scratch, dest);
            retro_vram_save_16x16(dest, scratch);
            retro_vram_masked_blit_16x16(dest, g_sprite_offsets[s % NUM_SPRITES]);
        }
        
        end = read_pit();
        total += elapsed_ticks(start, end);
    }
    
    add_result("sprite_full x10 ind", total, iterations, SPRITE_BATCH_SIZE);
}

/*
 * Benchmark: Full sprite cycle - batch update (only 4 plane switches!)
 */
static void bench_sprite_full_batch(uint16_t iterations)
{
    uint16_t start, end;
    uint32_t total = 0;
    uint16_t i;
    retro_sprite_batch_entry_t entries[SPRITE_BATCH_SIZE];
    uint16_t scratch_base = SPRITE_CACHE_BASE - (SPRITE_BATCH_SIZE * 32);
    uint16_t s;
    
    /* Setup entries */
    for (s = 0; s < SPRITE_BATCH_SIZE; s++) {
        uint16_t dest = (s % 5) * 2 + ((s / 5) * LOGICAL_STRIDE * 16);
        entries[s].old_screen_offset = dest;  /* Same position for benchmark */
        entries[s].new_screen_offset = dest;
        entries[s].sprite_offset = g_sprite_offsets[s % NUM_SPRITES];
        entries[s].scratch_offset = scratch_base + (s * 32);
        entries[s].flags = 0;
    }
    
    for (i = 0; i < iterations; i++) {
        start = read_pit();
        
        retro_sprite_batch_update(
            (const retro_sprite_batch_entry_t __far *)entries,
            SPRITE_BATCH_SIZE,
            LOGICAL_STRIDE
        );
        
        end = read_pit();
        total += elapsed_ticks(start, end);
    }
    
    add_result("sprite_full x10 bat", total, iterations, SPRITE_BATCH_SIZE);
}

/* ===== RESULTS DISPLAY ===== */

static void print_results(void)
{
    int i;
    
    /* Return to text mode */
    retro_vga_set_mode(0x03);
    
    printf("=== Retro Engine Benchmark Results ===\n\n");
    printf("PIT Frequency: %lu Hz (~0.838 us/tick)\n\n", PIT_FREQ);
    printf("%-24s %8s %8s %8s %8s\n", 
           "Function", "Ticks", "Iters", "Ticks/Op", "us/Op");
    printf("%-24s %8s %8s %8s %8s\n",
           "------------------------", "--------", "--------", "--------", "--------");
    
    for (i = 0; i < g_num_results; i++) {
        benchmark_result_t *r = &g_results[i];
        uint32_t total_ops = (uint32_t)r->iterations * r->ops_per_iter;
        uint32_t ticks_per_op = r->total_ticks / total_ops;
        uint32_t us_per_op = (ticks_per_op * 838) / 1000;  /* 0.838 us/tick */
        
        printf("%-24s %8lu %8u %8lu %8lu\n",
               r->name, r->total_ticks, r->iterations, 
               ticks_per_op, us_per_op);
    }
    
    printf("\nPress any key for analysis...\n");
    getch();
    
    /* Calculate speedup for batch vs individual */
    printf("=== Speedup Analysis ===\n\n");
    
    for (i = 0; i < g_num_results - 1; i++) {
        /* Look for individual vs batch pairs */
        if (g_results[i].ops_per_iter == g_results[i+1].ops_per_iter &&
            g_results[i].ops_per_iter > 1) {
            uint32_t ticks_indiv = g_results[i].total_ticks / g_results[i].iterations;
            uint32_t ticks_batch = g_results[i+1].total_ticks / g_results[i+1].iterations;
            
            if (ticks_batch > 0) {
                uint16_t speedup_pct = (uint16_t)((ticks_indiv * 100) / ticks_batch);
                uint32_t saved = ticks_indiv - ticks_batch;
                
                printf("%s vs %s:\n", g_results[i].name, g_results[i+1].name);
                printf("  Individual: %lu ticks, Batch: %lu ticks\n", 
                       ticks_indiv, ticks_batch);
                printf("  Speedup: %u%%, Saved: %lu ticks/call\n\n",
                       speedup_pct, saved);
            }
        }
    }
}

/* ===== MAIN ===== */

int main(void)
{
    uint16_t iterations = 100;
    
    printf("Retro Engine Benchmark\n");
    printf("Setting up VGA and tiles...\n");
    
    setup_tiles();
    setup_font_cache();
    setup_sprite_cache();
    
    printf("Running benchmarks (%u iterations each)...\n", iterations);
    printf("Press any key to start.\n");
    getch();
    
    /* Run tile benchmarks */
    bench_single_tile_copy(iterations * 10);  /* More iters for single tile */
    bench_single_tile_copy_packed(iterations * 10);  /* Optimized packed version */
    bench_tile_fill(iterations * 10);
    bench_save_restore(iterations * 10);
    
    /* Tile RAM vs VRAM comparison */
    bench_tile_ram_to_vram(iterations * 10);
    bench_tile_vram_to_vram(iterations * 10);
    
    /* Column benchmarks (individual vs batch) */
    bench_tile_copy_individual(iterations);
    bench_tile_copy_column(iterations);
    
    /* Row benchmarks (individual vs batch) */
    bench_tile_copy_row_individual(iterations);
    bench_tile_copy_row(iterations);
    
    /* Font benchmarks - RAM vs VRAM */
    bench_font_ram_to_vram(iterations);
    bench_font_vram_to_vram(iterations);
    bench_font_ram_to_vram_shifted(iterations);
    bench_font_vram_to_vram_shifted(iterations);
    
    /* Sprite benchmarks - single vs batch */
    bench_sprite_single(iterations * 10);
    bench_sprite_individual(iterations);
    bench_sprite_batch(iterations);
    
    /* Sprite FULL cycle benchmarks (restore + save + render) */
    bench_sprite_full_individual(iterations);
    bench_sprite_full_batch(iterations);
    
    /* Display results */
    print_results();
    
    printf("Press any key to exit.\n");
    getch();
    
    return 0;
}
