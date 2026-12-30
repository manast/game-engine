/*
 * Optimized ASM VRAM benchmark - comparing sprite sizes
 * Tests 16x16 (4 bytes/row) vs 32x16 (8 bytes/row)
 */

#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <stdio.h>

typedef unsigned char  uint8_t;
typedef unsigned short uint16_t;
typedef unsigned long  uint32_t;

#define VGA_SEQ_INDEX    0x3C4
#define VGA_GC_INDEX     0x3CE
#define PIT_CHANNEL_0    0x40
#define PIT_COMMAND      0x43

#define ITERATIONS       5000
#define STRIDE           256

#define SCREEN_OFFSET    0x1000
#define SCRATCH_OFFSET   0x8000

/* RAM buffers: 16x16 = 256 bytes, 32x16 = 512 bytes */
static uint8_t ram_scratch_16[256];
static uint8_t ram_scratch_32[512];

/* 16x16 ASM functions */
extern void bench_save_vram(uint16_t screen, uint16_t scratch, uint16_t stride);
extern void bench_restore_vram(uint16_t screen, uint16_t scratch, uint16_t stride);
extern void bench_save_ram(uint16_t screen, uint8_t far *ram, uint16_t stride);
extern void bench_restore_ram(uint16_t screen, uint8_t far *ram, uint16_t stride);

/* 32x16 ASM functions */
extern void bench_save_vram_32(uint16_t screen, uint16_t scratch, uint16_t stride);
extern void bench_restore_vram_32(uint16_t screen, uint16_t scratch, uint16_t stride);
extern void bench_save_ram_32(uint16_t screen, uint8_t far *ram, uint16_t stride);
extern void bench_restore_ram_32(uint16_t screen, uint8_t far *ram, uint16_t stride);

#pragma aux bench_save_vram      "_*" parm caller [];
#pragma aux bench_restore_vram   "_*" parm caller [];
#pragma aux bench_save_ram       "_*" parm caller [];
#pragma aux bench_restore_ram    "_*" parm caller [];
#pragma aux bench_save_vram_32   "_*" parm caller [];
#pragma aux bench_restore_vram_32 "_*" parm caller [];
#pragma aux bench_save_ram_32    "_*" parm caller [];
#pragma aux bench_restore_ram_32 "_*" parm caller [];

static uint16_t read_pit(void)
{
    uint16_t count;
    outp(PIT_COMMAND, 0x00);
    count = inp(PIT_CHANNEL_0);
    count |= (uint16_t)inp(PIT_CHANNEL_0) << 8;
    return count;
}

static uint16_t elapsed(uint16_t start, uint16_t end)
{
    if (start >= end) return start - end;
    return start + (65536U - end);
}

static void set_mode13h(void)
{
    union REGS regs;
    regs.h.ah = 0x00;
    regs.h.al = 0x13;
    int86(0x10, &regs, &regs);
}

static void set_text_mode(void)
{
    union REGS regs;
    regs.h.ah = 0x00;
    regs.h.al = 0x03;
    int86(0x10, &regs, &regs);
}

static void set_modex(void)
{
    set_mode13h();
    outp(VGA_SEQ_INDEX, 0x04);
    outp(VGA_SEQ_INDEX + 1, 0x06);
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_INDEX + 1, 0x0F);
}

int main(void)
{
    uint16_t start, end;
    /* 16x16 timings */
    uint16_t v16_save, v16_rest, v16_total;
    uint16_t r16_save, r16_rest, r16_total;
    /* 32x16 timings */
    uint16_t v32_save, v32_rest, v32_total;
    uint16_t r32_save, r32_rest, r32_total;
    long i;
    
    printf("Sprite Save/Restore Benchmark\n");
    printf("==============================\n");
    printf("Comparing 16x16 vs 32x16 sprites\n");
    printf("Stride: %d, Iterations: %d\n\n", STRIDE, ITERATIONS);
    printf("Press any key to start...\n");
    getch();
    
    set_modex();
    
    /* ========== 16x16 Tests ========== */
    
    start = read_pit();
    for (i = 0; i < ITERATIONS; i++) {
        bench_save_vram(SCREEN_OFFSET, SCRATCH_OFFSET, STRIDE);
    }
    end = read_pit();
    v16_save = elapsed(start, end);
    
    start = read_pit();
    for (i = 0; i < ITERATIONS; i++) {
        bench_restore_vram(SCREEN_OFFSET, SCRATCH_OFFSET, STRIDE);
    }
    end = read_pit();
    v16_rest = elapsed(start, end);
    
    start = read_pit();
    for (i = 0; i < ITERATIONS; i++) {
        bench_save_ram(SCREEN_OFFSET, ram_scratch_16, STRIDE);
    }
    end = read_pit();
    r16_save = elapsed(start, end);
    
    start = read_pit();
    for (i = 0; i < ITERATIONS; i++) {
        bench_restore_ram(SCREEN_OFFSET, ram_scratch_16, STRIDE);
    }
    end = read_pit();
    r16_rest = elapsed(start, end);
    
    /* ========== 32x16 Tests ========== */
    
    start = read_pit();
    for (i = 0; i < ITERATIONS; i++) {
        bench_save_vram_32(SCREEN_OFFSET, SCRATCH_OFFSET, STRIDE);
    }
    end = read_pit();
    v32_save = elapsed(start, end);
    
    start = read_pit();
    for (i = 0; i < ITERATIONS; i++) {
        bench_restore_vram_32(SCREEN_OFFSET, SCRATCH_OFFSET, STRIDE);
    }
    end = read_pit();
    v32_rest = elapsed(start, end);
    
    start = read_pit();
    for (i = 0; i < ITERATIONS; i++) {
        bench_save_ram_32(SCREEN_OFFSET, ram_scratch_32, STRIDE);
    }
    end = read_pit();
    r32_save = elapsed(start, end);
    
    start = read_pit();
    for (i = 0; i < ITERATIONS; i++) {
        bench_restore_ram_32(SCREEN_OFFSET, ram_scratch_32, STRIDE);
    }
    end = read_pit();
    r32_rest = elapsed(start, end);
    
    set_text_mode();
    
    v16_total = v16_save + v16_rest;
    r16_total = r16_save + r16_rest;
    v32_total = v32_save + v32_rest;
    r32_total = r32_save + r32_rest;
    
    printf("\n=== 16x16 SPRITE (4 bytes/row, 64 bytes total) ===\n");
    printf("VRAM (WM1):  Save %5u  Restore %5u  Total %5u\n", v16_save, v16_rest, v16_total);
    printf("RAM (4 planes): Save %5u  Restore %5u  Total %5u\n", r16_save, r16_rest, r16_total);
    if (v16_total < r16_total)
        printf("  -> VRAM is %.2fx faster\n", (float)r16_total / v16_total);
    else
        printf("  -> RAM is %.2fx faster\n", (float)v16_total / r16_total);
    
    printf("\n=== 32x16 SPRITE (8 bytes/row, 128 bytes total) ===\n");
    printf("VRAM (WM1):  Save %5u  Restore %5u  Total %5u\n", v32_save, v32_rest, v32_total);
    printf("RAM (4 planes): Save %5u  Restore %5u  Total %5u\n", r32_save, r32_rest, r32_total);
    if (v32_total < r32_total)
        printf("  -> VRAM is %.2fx faster\n", (float)r32_total / v32_total);
    else
        printf("  -> RAM is %.2fx faster\n", (float)v32_total / r32_total);
    
    printf("\n=== EFFICIENCY (ticks per pixel) ===\n");
    printf("16x16 (256 px): VRAM %.3f  RAM %.3f\n", 
           (float)v16_total / 256, (float)r16_total / 256);
    printf("32x16 (512 px): VRAM %.3f  RAM %.3f\n", 
           (float)v32_total / 512, (float)r32_total / 512);
    
    printf("\n=== SIZE COMPARISON ===\n");
    printf("32x16 vs 16x16 (VRAM): %.2fx time for 2x pixels\n", 
           (float)v32_total / v16_total);
    printf("32x16 vs 16x16 (RAM):  %.2fx time for 2x pixels\n", 
           (float)r32_total / r16_total);
    
    printf("\nPress any key to exit...\n");
    getch();
    
    return 0;
}
