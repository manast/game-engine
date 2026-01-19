/*
 * Mode X Tile Test - Simple tile rendering test
 */
#include <conio.h>
#include <dos.h>
#include <i86.h>
#include <stdint.h>

/* VGA Ports */
#define VGA_SEQ_INDEX     0x3C4
#define VGA_SEQ_DATA      0x3C5
#define VGA_GC_INDEX      0x3CE
#define VGA_GC_DATA       0x3CF
#define VGA_CRTC_INDEX    0x3D4
#define VGA_CRTC_DATA     0x3D5

/* Screen constants */
#define SCREEN_WIDTH     320
#define SCREEN_STRIDE    84      /* 21 tiles × 4 bytes = 84 bytes (for scroll slack) */
#define TILE_SIZE        16
#define TILE_BYTES       4       /* 16 pixels / 4 planes */

/* Buffer geometry for scrolling */
#define TILES_X          21      /* 20 visible + 1 slack */
#define TILES_Y          14      /* 13 visible + 1 slack */

/* Tile cache location */
#define TILE_CACHE       0xF000

/* ASM blitters - must use stack-based calling convention */
#pragma aux modex_blit_tile parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_blit_row parm caller [] modify [ax bx cx dx si di es ds]
#pragma aux modex_blit_column parm caller [] modify [ax bx cx dx si di es ds]

extern void modex_blit_tile(uint16_t dest, uint16_t src, uint16_t stride);
extern void modex_blit_row(uint16_t dest, const uint16_t __far *tile_offsets,
                           uint16_t num_tiles, uint16_t stride);
extern void modex_blit_column(uint16_t dest, const uint16_t __far *tile_offsets,
                              uint16_t num_tiles, uint16_t stride);

/* VRAM pointer */
static uint8_t __far *g_vram = (uint8_t __far *)0xA0000000L;

/* Wait for vertical blank */
static void wait_vblank(void)
{
    while (inp(0x3DA) & 0x08);   /* Wait for vblank to end */
    while (!(inp(0x3DA) & 0x08)); /* Wait for vblank to start */
}

/*
 * Set hardware scroll registers for Mode X.
 * start_addr: VRAM byte offset for top-left of screen
 * pel_pan: fine horizontal scroll (0-3 pixels)
 * 
 * In 256-color modes, AC Pel Panning uses values 0,2,4,6 (multiply by 2).
 * Must be called during vblank for smooth scrolling.
 */
static void set_scroll(uint16_t start_addr, uint8_t pel_pan)
{
    _disable();
    
    /* Set start address */
    outp(VGA_CRTC_INDEX, 0x0C);
    outp(VGA_CRTC_DATA, start_addr >> 8);
    outp(VGA_CRTC_INDEX, 0x0D);
    outp(VGA_CRTC_DATA, start_addr & 0xFF);
    
    /* Set pel pan (AC 0x13) - multiply by 2 for 256-color modes */
    inp(0x3DA);                 /* Reset AC flip-flop */
    outp(0x3C0, 0x13 | 0x20);   /* Index 0x13, keep palette enabled */
    outp(0x3C0, (pel_pan & 0x03) << 1);  /* Values 0, 2, 4, 6 */
    
    _enable();
}

/* Simple 16x16 test tile - checkerboard pattern */
static const uint8_t tile_checker[16][16] = {
    { 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2},
    { 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2},
    { 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1},
    { 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1},
    { 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2},
    { 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2},
    { 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1},
    { 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1},
    { 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2},
    { 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2},
    { 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1},
    { 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1},
    { 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2},
    { 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2},
    { 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1},
    { 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1}
};

/* Red/yellow gradient tile */
static const uint8_t tile_gradient[16][16] = {
    { 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4},
    { 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4},
    { 4,12,12,12,12,12,12,12,12,12,12,12,12,12,12, 4},
    { 4,12,12,12,12,12,12,12,12,12,12,12,12,12,12, 4},
    { 4,12,12,14,14,14,14,14,14,14,14,14,14,12,12, 4},
    { 4,12,12,14,14,14,14,14,14,14,14,14,14,12,12, 4},
    { 4,12,12,14,14,14,14,14,14,14,14,14,14,12,12, 4},
    { 4,12,12,14,14,14,14,14,14,14,14,14,14,12,12, 4},
    { 4,12,12,14,14,14,14,14,14,14,14,14,14,12,12, 4},
    { 4,12,12,14,14,14,14,14,14,14,14,14,14,12,12, 4},
    { 4,12,12,14,14,14,14,14,14,14,14,14,14,12,12, 4},
    { 4,12,12,14,14,14,14,14,14,14,14,14,14,12,12, 4},
    { 4,12,12,12,12,12,12,12,12,12,12,12,12,12,12, 4},
    { 4,12,12,12,12,12,12,12,12,12,12,12,12,12,12, 4},
    { 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4},
    { 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4}
};

/* Initialize Mode X (320x200, 256 colors, unchained) */
static void modex_init(void)
{
    union REGS regs;
    uint16_t i;
    
    /* Start with standard Mode 13h */
    regs.w.ax = 0x0013;
    int86(0x10, &regs, &regs);
    
    /* Turn off Chain-4 (sequencer reg 4) */
    outp(VGA_SEQ_INDEX, 0x04);
    outp(VGA_SEQ_DATA, 0x06);
    
    /* Set 256-color shift mode in GC Mode register */
    /* Bit 6 MUST be 1 for 256-color, bits 0-1 = write mode */
    outp(VGA_GC_INDEX, 0x05);
    outp(VGA_GC_DATA, 0x40);    /* Write Mode 0 + bit 6 */
    
    /* Disable odd/even mode in GC Misc register */
    outp(VGA_GC_INDEX, 0x06);
    outp(VGA_GC_DATA, 0x05);
    
    /* Turn off doubleword mode, enable byte mode in CRTC */
    outp(VGA_CRTC_INDEX, 0x14);
    outp(VGA_CRTC_DATA, 0x00);
    outp(VGA_CRTC_INDEX, 0x17);
    outp(VGA_CRTC_DATA, 0xE3);
    
    /* Set logical width - CRTC counts WORDS, so stride / 2 */
    outp(VGA_CRTC_INDEX, 0x13);
    outp(VGA_CRTC_DATA, SCREEN_STRIDE / 2);  /* 84 / 2 = 42 */
    
    /* Clear all planes */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);   /* All planes */
    for (i = 0; i < 0x8000; i++) {
        g_vram[i] = 0;
    }
}

/* Return to text mode */
static void modex_shutdown(void)
{
    union REGS regs;
    regs.w.ax = 0x0003;
    int86(0x10, &regs, &regs);
}

/* Set up EGA palette for colors 0-15 */
static void setup_palette(void)
{
    static const uint8_t ega_palette[16][3] = {
        {  0,  0,  0 },  /*  0: Black */
        {  0,  0, 42 },  /*  1: Blue */
        {  0, 42,  0 },  /*  2: Green */
        {  0, 42, 42 },  /*  3: Cyan */
        { 42,  0,  0 },  /*  4: Red */
        { 42,  0, 42 },  /*  5: Magenta */
        { 42, 21,  0 },  /*  6: Brown */
        { 42, 42, 42 },  /*  7: Light Gray */
        { 21, 21, 21 },  /*  8: Dark Gray */
        { 21, 21, 63 },  /*  9: Light Blue */
        { 21, 63, 21 },  /* 10: Light Green */
        { 21, 63, 63 },  /* 11: Light Cyan */
        { 63, 21, 21 },  /* 12: Light Red */
        { 63, 21, 63 },  /* 13: Light Magenta */
        { 63, 63, 21 },  /* 14: Yellow */
        { 63, 63, 63 }   /* 15: White */
    };
    uint8_t i;
    
    outp(0x3C8, 0);
    for (i = 0; i < 16; i++) {
        outp(0x3C9, ega_palette[i][0]);
        outp(0x3C9, ega_palette[i][1]);
        outp(0x3C9, ega_palette[i][2]);
    }
}

/*
 * Upload a 16x16 tile to VRAM cache in packed Mode X format.
 * 
 * Mode X layout: Each address contains one pixel from each of 4 planes.
 * For a 16-pixel wide tile: 4 bytes per row (pixels 0,4,8,12 in byte 0, etc.)
 * Total: 4 bytes × 16 rows = 64 bytes per tile.
 */
static void upload_tile(uint16_t cache_offset, const uint8_t tile[16][16])
{
    uint16_t row, col;
    
    for (row = 0; row < 16; row++) {
        for (col = 0; col < 16; col++) {
            uint8_t plane = col & 3;           /* Which plane (0-3) */
            uint16_t byte_x = col >> 2;        /* Which byte in row (0-3) */
            uint16_t addr = cache_offset + row * 4 + byte_x;
            
            /* Select single plane for writing */
            outp(VGA_SEQ_INDEX, 0x02);
            outp(VGA_SEQ_DATA, 1 << plane);
            
            g_vram[addr] = tile[row][col];
        }
    }
    
    /* Restore all planes enabled */
    outp(VGA_SEQ_INDEX, 0x02);
    outp(VGA_SEQ_DATA, 0x0F);
}

int main(void)
{
    uint16_t tile0_offset = TILE_CACHE;
    uint16_t tile1_offset = TILE_CACHE + 64;
    uint16_t row_tiles[TILES_X];
    int x, y;
    int scroll_x = 0;
    int scroll_y = 0;
    int key;
    
    modex_init();
    setup_palette();
    
    /* Upload tiles to cache */
    upload_tile(tile0_offset, tile_checker);
    upload_tile(tile1_offset, tile_gradient);
    
    /* Fill screen using row blitter */
    for (y = 0; y < TILES_Y; y++) {
        for (x = 0; x < TILES_X; x++) {
            row_tiles[x] = ((x + y) & 1) ? tile1_offset : tile0_offset;
        }
        modex_blit_row(y * 16 * SCREEN_STRIDE, row_tiles, TILES_X, SCREEN_STRIDE);
    }
    
    /* Scroll demo - arrow keys to scroll, ESC to quit */
    while (1) {
        wait_vblank();
        
        /* Calculate start address and pel pan from scroll position */
        {
            uint16_t byte_x = scroll_x >> 2;      /* Byte offset (4 pixels per byte) */
            uint8_t pel_pan = scroll_x & 3;       /* Pixel within byte (0-3) */
            
            uint16_t tile_y = scroll_y >> 4;      /* Tile row */
            uint8_t pixel_y = scroll_y & 15;      /* Pixel within tile (0-15) */
            
            uint16_t start_addr = (tile_y * 16 + pixel_y) * SCREEN_STRIDE + byte_x;
            
            set_scroll(start_addr, pel_pan);
        }
        
        /* Check for keypress */
        if (kbhit()) {
            key = getch();
            if (key == 27) break;  /* ESC */
            if (key == 0) {
                key = getch();  /* Get extended key */
                switch (key) {
                    case 72: scroll_y = (scroll_y > 0) ? scroll_y - 1 : 0; break;  /* Up */
                    case 80: scroll_y = (scroll_y < 48) ? scroll_y + 1 : 48; break;  /* Down */
                    case 75: scroll_x = (scroll_x > 0) ? scroll_x - 1 : 0; break;  /* Left */
                    case 77: scroll_x = (scroll_x < 16) ? scroll_x + 1 : 16; break;  /* Right */
                }
            }
        }
    }
    
    modex_shutdown();
    return 0;
}
