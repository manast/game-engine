/*
 * VRAM vs RAM Copy Benchmark
 * 
 * Compares performance of:
 * 1. VRAM→VRAM copy (Write Mode 1, latch-based)
 * 2. RAM→VRAM copy (Write Mode 0, CPU transfer)
 * 
 * This determines whether saving sprite backgrounds to system RAM
 * would be faster than VRAM-based save/restore.
 */

#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

/* Use Watcom native types instead of stdint.h */
typedef unsigned char  uint8_t;
typedef unsigned short uint16_t;
typedef unsigned long  uint32_t;

/* VGA ports */
#define VGA_SEQ_INDEX    0x3C4
#define VGA_SEQ_DATA     0x3C5
#define VGA_GC_INDEX     0x3CE
#define VGA_GC_DATA      0x3CF

/* PIT timer for benchmarking */
#define PIT_CHANNEL_0    0x40
#define PIT_COMMAND      0x43

static uint8_t far *vram = (uint8_t far *)0xA0000000L;

/* RAM buffer for RAM-based operations (16x16 sprite = 64 bytes per plane) */
static uint8_t ram_buffer[256];     /* 64 bytes × 4 planes */
static uint8_t ram_tile[64];        /* One plane of tile data */

/*
 * Read PIT counter (counts DOWN from 65535)
 */
static uint16_t read_pit(void)
{
    uint16_t count;
    outp(PIT_COMMAND, 0x00);  /* Latch channel 0 */
    count = inp(PIT_CHANNEL_0);
    count |= (uint16_t)inp(PIT_CHANNEL_0) << 8;
    return count;
}

static uint16_t elapsed_ticks(uint16_t start, uint16_t end)
{
    if (start >= end) return start - end;
    return start + (65536U - end);
}

/*
 * Clear VRAM manually (no _fmemset to avoid 386 instructions)
 */
static void clear_vram(void)
{
    uint16_t i;
    outpw(VGA_SEQ_INDEX, 0x0F02);  /* Enable all planes */
    for (i = 0; i < 0x8000; i++) {
        vram[i] = 0;
    }
}

/*
 * Set Mode X (320x200, 256 colors, planar)
 */
static void set_modex(void)
{
    union REGS regs;
    
    /* Start with mode 13h */
    regs.w.ax = 0x0013;
    int86(0x10, &regs, &regs);
    
    /* Disable chain-4 */
    outpw(VGA_SEQ_INDEX, 0x0604);  /* Memory mode: disable chain-4 */
    
    /* Clear VRAM */
    clear_vram();
    
    /* Set stride to 80 bytes (320 pixels / 4 planes) */
    outp(0x3D4, 0x13);
    outp(0x3D5, 40);  /* 40 words = 80 bytes */
}

/*
 * Fill VRAM "tile cache" with test pattern
 */
static void setup_tile_cache(uint16_t cache_offset)
{
    int plane, row;
    
    for (plane = 0; plane < 4; plane++) {
        /* Select plane */
        outpw(VGA_SEQ_INDEX, (1 << (plane + 8)) | 0x02);
        
        for (row = 0; row < 16; row++) {
            /* Fill with distinguishable pattern */
            vram[cache_offset + row * 4 + 0] = 0x11 + plane;
            vram[cache_offset + row * 4 + 1] = 0x22 + plane;
            vram[cache_offset + row * 4 + 2] = 0x33 + plane;
            vram[cache_offset + row * 4 + 3] = 0x44 + plane;
        }
    }
    
    /* Restore all planes */
    outpw(VGA_SEQ_INDEX, 0x0F02);
}

/*
 * Fill RAM buffer with test pattern
 */
static void setup_ram_buffer(void)
{
    int i;
    for (i = 0; i < 256; i++) {
        ram_buffer[i] = (uint8_t)(i & 0xFF);
    }
    for (i = 0; i < 64; i++) {
        ram_tile[i] = (uint8_t)((i * 3) & 0xFF);
    }
}

/* ========================================================================
 * VRAM→VRAM Copy (Write Mode 1)
 * Used by current save/restore system
 * ======================================================================== */

/*
 * Copy 16x16 tile using Write Mode 1 (latch copy)
 * Source and dest are both in VRAM
 * Stride = bytes per row in VRAM
 */
static void copy_vram_to_vram_wm1(uint16_t src, uint16_t dst, uint16_t stride)
{
    volatile uint8_t dummy;
    int row;
    
    /* Set Write Mode 1 */
    outpw(VGA_GC_INDEX, 0x0105);   /* GC Mode = Write Mode 1 */
    outpw(VGA_SEQ_INDEX, 0x0F02); /* All planes */
    
    for (row = 0; row < 16; row++) {
        /* Each row is 4 bytes (16 pixels / 4 planes) */
        dummy = vram[src];     vram[dst] = dummy;
        dummy = vram[src + 1]; vram[dst + 1] = dummy;
        dummy = vram[src + 2]; vram[dst + 2] = dummy;
        dummy = vram[src + 3]; vram[dst + 3] = dummy;
        src += stride;
        dst += stride;
    }
    
    /* Restore Write Mode 0 */
    outpw(VGA_GC_INDEX, 0x0005);
}

/*
 * Interleaved tile copy - source at screen stride spacing
 */
static void copy_vram_to_vram_wm1_strided(uint16_t src, uint16_t dst, 
                                          uint16_t src_stride, uint16_t dst_stride)
{
    volatile uint8_t dummy;
    int row;
    
    outpw(VGA_GC_INDEX, 0x0105);
    outpw(VGA_SEQ_INDEX, 0x0F02);
    
    for (row = 0; row < 16; row++) {
        dummy = vram[src];     vram[dst] = dummy;
        dummy = vram[src + 1]; vram[dst + 1] = dummy;
        dummy = vram[src + 2]; vram[dst + 2] = dummy;
        dummy = vram[src + 3]; vram[dst + 3] = dummy;
        src += src_stride;
        dst += dst_stride;
    }
    
    outpw(VGA_GC_INDEX, 0x0005);
}

/* ========================================================================
 * RAM→VRAM Copy (Write Mode 0)
 * Alternative approach: save to system RAM
 * ======================================================================== */

/*
 * Copy from system RAM to VRAM, one plane at a time
 * This is what RAM-based save/restore would use
 */
static void copy_ram_to_vram(const uint8_t *src, uint16_t dst, uint16_t stride)
{
    int plane, row;
    
    /* Write Mode 0 (default) */
    outpw(VGA_GC_INDEX, 0x0005);
    
    for (plane = 0; plane < 4; plane++) {
        uint16_t d = dst;
        const uint8_t *s = src + plane * 64;  /* 64 bytes per plane */
        
        /* Select plane */
        outpw(VGA_SEQ_INDEX, (1 << (plane + 8)) | 0x02);
        
        for (row = 0; row < 16; row++) {
            vram[d]     = *s++;
            vram[d + 1] = *s++;
            vram[d + 2] = *s++;
            vram[d + 3] = *s++;
            d += stride;
        }
    }
    
    /* Restore all planes */
    outpw(VGA_SEQ_INDEX, 0x0F02);
}

/*
 * Copy from VRAM to system RAM, one plane at a time
 * This is the SLOW part - VRAM reads
 */
static void copy_vram_to_ram(uint16_t src, uint8_t *dst, uint16_t stride)
{
    int plane, row;
    
    /* Read Mode 0 (default) */
    outpw(VGA_GC_INDEX, 0x0005);
    
    for (plane = 0; plane < 4; plane++) {
        uint16_t s = src;
        uint8_t *d = dst + plane * 64;
        
        /* Select read plane */
        outpw(VGA_GC_INDEX, (plane << 8) | 0x04);  /* Read Map Select */
        
        for (row = 0; row < 16; row++) {
            *d++ = vram[s];
            *d++ = vram[s + 1];
            *d++ = vram[s + 2];
            *d++ = vram[s + 3];
            s += stride;
        }
    }
}

/* ========================================================================
 * Benchmark Functions
 * ======================================================================== */

#define ITERATIONS 1000
#define SCREEN_STRIDE 80    /* Mode X: 320/4 = 80 bytes */
#define CACHE_OFFSET 0xF000 /* Tile cache location */

static void wait_vsync(void)
{
    while (inp(0x3DA) & 0x08);   /* Wait for vsync end */
    while (!(inp(0x3DA) & 0x08)); /* Wait for vsync start */
}

int main(void)
{
    uint16_t start, end;
    uint32_t total_vram_vram = 0;
    uint32_t total_ram_vram = 0;
    uint32_t total_vram_ram = 0;
    uint32_t total_save_restore_vram = 0;
    uint32_t total_save_restore_ram = 0;
    int i;
    uint16_t screen_pos = SCREEN_STRIDE * 50 + 20;  /* Middle of screen */
    
    printf("VRAM vs RAM Copy Benchmark\n");
    printf("==========================\n\n");
    printf("Testing %d iterations of 16x16 tile operations...\n", ITERATIONS);
    printf("Press any key to start...\n");
    getch();
    
    /* Initialize */
    set_modex();
    setup_tile_cache(CACHE_OFFSET);
    setup_ram_buffer();
    
    /* Warm up */
    for (i = 0; i < 10; i++) {
        copy_vram_to_vram_wm1(CACHE_OFFSET, screen_pos, SCREEN_STRIDE);
    }
    
    /* ===== Benchmark 1: VRAM→VRAM (Write Mode 1) ===== */
    wait_vsync();
    start = read_pit();
    
    for (i = 0; i < ITERATIONS; i++) {
        copy_vram_to_vram_wm1(CACHE_OFFSET, screen_pos, SCREEN_STRIDE);
    }
    
    end = read_pit();
    total_vram_vram = elapsed_ticks(start, end);
    
    /* ===== Benchmark 2: RAM→VRAM ===== */
    wait_vsync();
    start = read_pit();
    
    for (i = 0; i < ITERATIONS; i++) {
        copy_ram_to_vram(ram_buffer, screen_pos, SCREEN_STRIDE);
    }
    
    end = read_pit();
    total_ram_vram = elapsed_ticks(start, end);
    
    /* ===== Benchmark 3: VRAM→RAM ===== */
    wait_vsync();
    start = read_pit();
    
    for (i = 0; i < ITERATIONS; i++) {
        copy_vram_to_ram(screen_pos, ram_buffer, SCREEN_STRIDE);
    }
    
    end = read_pit();
    total_vram_ram = elapsed_ticks(start, end);
    
    /* ===== Benchmark 4: Full VRAM save+restore cycle ===== */
    /* Simulates: save_bg() then restore_bg() using VRAM scratch */
    wait_vsync();
    start = read_pit();
    
    for (i = 0; i < ITERATIONS; i++) {
        /* Save: screen → scratch (VRAM→VRAM) */
        copy_vram_to_vram_wm1(screen_pos, CACHE_OFFSET + 0x100, SCREEN_STRIDE);
        /* Restore: scratch → screen (VRAM→VRAM) */
        copy_vram_to_vram_wm1(CACHE_OFFSET + 0x100, screen_pos, SCREEN_STRIDE);
    }
    
    end = read_pit();
    total_save_restore_vram = elapsed_ticks(start, end);
    
    /* ===== Benchmark 5: Full RAM save+restore cycle ===== */
    /* Simulates: save_bg() then restore_bg() using system RAM */
    wait_vsync();
    start = read_pit();
    
    for (i = 0; i < ITERATIONS; i++) {
        /* Save: screen → RAM (VRAM→RAM - slow!) */
        copy_vram_to_ram(screen_pos, ram_buffer, SCREEN_STRIDE);
        /* Restore: RAM → screen (RAM→VRAM) */
        copy_ram_to_vram(ram_buffer, screen_pos, SCREEN_STRIDE);
    }
    
    end = read_pit();
    total_save_restore_ram = elapsed_ticks(start, end);
    
    /* Return to text mode and print results */
    {
        union REGS regs;
        regs.w.ax = 0x0003;
        int86(0x10, &regs, &regs);
    }
    
    printf("\n");
    printf("Results (%d iterations, 16x16 tiles, stride=%d):\n", ITERATIONS, SCREEN_STRIDE);
    printf("================================================\n\n");
    
    printf("Individual Operations:\n");
    printf("  VRAM->VRAM (WM1):     %5lu ticks  (%lu ticks/op)\n", 
           total_vram_vram, total_vram_vram / ITERATIONS);
    printf("  RAM->VRAM:            %5lu ticks  (%lu ticks/op)\n", 
           total_ram_vram, total_ram_vram / ITERATIONS);
    printf("  VRAM->RAM:            %5lu ticks  (%lu ticks/op)\n", 
           total_vram_ram, total_vram_ram / ITERATIONS);
    
    printf("\nFull Save+Restore Cycles:\n");
    printf("  VRAM-based (2x WM1):  %5lu ticks  (%lu ticks/op)\n", 
           total_save_restore_vram, total_save_restore_vram / ITERATIONS);
    printf("  RAM-based (V2R+R2V):  %5lu ticks  (%lu ticks/op)\n", 
           total_save_restore_ram, total_save_restore_ram / ITERATIONS);
    
    printf("\nAnalysis:\n");
    if (total_save_restore_vram < total_save_restore_ram) {
        printf("  VRAM-based save/restore is %.1fx FASTER\n",
               (float)total_save_restore_ram / total_save_restore_vram);
        printf("  --> Keep using VRAM scratch buffers\n");
    } else {
        printf("  RAM-based save/restore is %.1fx FASTER\n",
               (float)total_save_restore_vram / total_save_restore_ram);
        printf("  --> Consider switching to system RAM buffers\n");
    }
    
    printf("\nNote: 1 PIT tick = ~0.838 microseconds\n");
    printf("      On 386/33MHz: multiply ticks by ~28 for CPU cycles\n");
    
    printf("\nPress any key to exit...\n");
    getch();
    
    return 0;
}
