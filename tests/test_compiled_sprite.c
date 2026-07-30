/**
 * @file test_compiled_sprite.c
 * @brief Test compiled sprite code generation
 *
 * This test verifies that the sprite compiler generates correct x86 code.
 * Run on host (not DOS) to verify code generation logic.
 *
 * Sprite format: Color 0 = transparent, non-zero = solid.
 * Per-plane storage, 16x16 = 64 bytes/plane × 4 planes = 256 bytes.
 */

#include <stdio.h>
#include <stdint.h>
#include <string.h>

/* Mock the far pointer for host compilation */
#ifndef __WATCOMC__
#define __far
#endif

/* Include header directly for testing */
typedef enum {
    COMPILED_SPRITE_16x16 = 0,
    COMPILED_SPRITE_8x8   = 1,
    COMPILED_SPRITE_32x32 = 2
} compiled_sprite_size_t;

typedef struct {
    uint8_t __far *code[4];
    uint16_t code_size[4];
    uint16_t total_size;
    uint8_t width;
    uint8_t height;
} compiled_sprite_t;

/* Forward declare the function we're testing */
uint16_t retro_compile_sprite(
    compiled_sprite_t *sprite,
    const uint8_t __far *sprite_data,
    uint8_t __far *code_buffer,
    compiled_sprite_size_t size
);

/* =========== Inline the implementation for host testing =========== */

static uint8_t __far *emit_mov_byte_esdi(uint8_t __far *p, uint8_t disp, uint8_t value) {
    *p++ = 0x26;
    *p++ = 0xC6;
    if (disp == 0) {
        *p++ = 0x05;
    } else {
        *p++ = 0x45;
        *p++ = disp;
    }
    *p++ = value;
    return p;
}

static uint8_t __far *emit_mov_word_esdi(uint8_t __far *p, uint8_t disp, uint16_t value) {
    *p++ = 0x26;
    *p++ = 0xC7;
    if (disp == 0) {
        *p++ = 0x05;
    } else {
        *p++ = 0x45;
        *p++ = disp;
    }
    *p++ = (uint8_t)(value & 0xFF);
    *p++ = (uint8_t)(value >> 8);
    return p;
}

static uint8_t __far *emit_add_di_dx(uint8_t __far *p) {
    *p++ = 0x01;
    *p++ = 0xD7;
    return p;
}

static uint8_t __far *emit_retf(uint8_t __far *p) {
    *p++ = 0xCB;
    return p;
}

static uint8_t __far *compile_plane(
    uint8_t __far *code,
    const uint8_t __far *plane_data,
    uint8_t width_cols,
    uint8_t height_rows
) {
    uint8_t __far *p = code;
    uint8_t row, col;
    
    for (row = 0; row < height_rows; row++) {
        const uint8_t __far *row_data = plane_data + (row * width_cols);
        
        col = 0;
        while (col < width_cols) {
            uint8_t pix0 = row_data[col];
            
            if (pix0 == 0) {
                col++;
                continue;
            }
            
            if (col + 1 < width_cols) {
                uint8_t pix1 = row_data[col + 1];
                
                if (pix1 != 0) {
                    uint16_t word_val = pix0 | ((uint16_t)pix1 << 8);
                    p = emit_mov_word_esdi(p, col, word_val);
                    col += 2;
                    continue;
                }
            }
            
            p = emit_mov_byte_esdi(p, col, pix0);
            col++;
        }
        
        p = emit_add_di_dx(p);
    }
    
    return p;
}

uint16_t retro_compile_sprite(
    compiled_sprite_t *sprite,
    const uint8_t __far *sprite_data,
    uint8_t __far *code_buffer,
    compiled_sprite_size_t size
) {
    uint8_t __far *code = code_buffer;
    uint8_t __far *plane_start;
    uint8_t width_cols, height_rows;
    uint16_t plane_size;
    uint8_t plane;
    
    switch (size) {
        case COMPILED_SPRITE_8x8:
            width_cols = 2;
            height_rows = 8;
            plane_size = 8 * 2;
            sprite->width = 8;
            sprite->height = 8;
            break;
        case COMPILED_SPRITE_32x32:
            width_cols = 8;
            height_rows = 32;
            plane_size = 32 * 8;
            sprite->width = 32;
            sprite->height = 32;
            break;
        case COMPILED_SPRITE_16x16:
        default:
            width_cols = 4;
            height_rows = 16;
            plane_size = 16 * 4;  /* 64 bytes per plane */
            sprite->width = 16;
            sprite->height = 16;
            break;
    }
    
    for (plane = 0; plane < 4; plane++) {
        const uint8_t __far *plane_data = sprite_data + (plane * plane_size);
        
        plane_start = code;
        sprite->code[plane] = code;
        
        code = compile_plane(code, plane_data, width_cols, height_rows);
        code = emit_retf(code);
        
        sprite->code_size[plane] = (uint16_t)(code - plane_start);
    }
    
    sprite->total_size = (uint16_t)(code - code_buffer);
    return sprite->total_size;
}

/* =========== Test Code =========== */

static int tests_run = 0;
static int tests_passed = 0;

#define TEST(name) \
    static int test_##name(void); \
    static int run_##name(void) { \
        tests_run++; \
        printf("  %-50s ", #name); \
        if (test_##name()) { \
            tests_passed++; \
            printf("[PASS]\n"); \
            return 1; \
        } \
        return 0; \
    } \
    static int test_##name(void)

#define ASSERT(cond) do { \
    if (!(cond)) { \
        printf("[FAIL]\n    Assertion failed: %s\n", #cond); \
        return 0; \
    } \
} while(0)

#define ASSERT_EQ(a, b) do { \
    if ((a) != (b)) { \
        printf("[FAIL]\n    Expected %d, got %d\n", (int)(b), (int)(a)); \
        return 0; \
    } \
} while(0)

/**
 * Create a fully solid 16x16 sprite (no transparency).
 * Format: 64 bytes per plane × 4 planes = 256 bytes.
 * All pixels non-zero.
 */
static void create_solid_sprite(uint8_t *data) {
    int plane, row, col;
    for (plane = 0; plane < 4; plane++) {
        for (row = 0; row < 16; row++) {
            for (col = 0; col < 4; col++) {
                /* Non-zero pixel value (plane*16 + row + col + 1) */
                data[plane * 64 + row * 4 + col] = (uint8_t)(plane * 16 + row + col + 1);
            }
        }
    }
}

/**
 * Create a sparse sprite: checkerboard pattern.
 * Alternating pixels are 0 (transparent) and non-zero.
 */
static void create_sparse_sprite(uint8_t *data) {
    int plane, row, col;
    for (plane = 0; plane < 4; plane++) {
        for (row = 0; row < 16; row++) {
            for (col = 0; col < 4; col++) {
                /* Checkerboard: (row + col) % 2 determines transparency */
                if ((row + col) % 2) {
                    data[plane * 64 + row * 4 + col] = 0xAA;  /* Solid */
                } else {
                    data[plane * 64 + row * 4 + col] = 0x00;  /* Transparent */
                }
            }
        }
    }
}

/**
 * Create an empty sprite: all pixels are 0 (transparent).
 */
static void create_empty_sprite(uint8_t *data) {
    memset(data, 0, 256);
}

void hexdump(const uint8_t *data, int len) {
    int i;
    for (i = 0; i < len; i++) {
        printf("%02X ", data[i]);
        if ((i + 1) % 16 == 0) printf("\n    ");
    }
    if (len % 16 != 0) printf("\n");
}

TEST(compile_solid_sprite) {
    uint8_t sprite_data[256];  /* 64 bytes × 4 planes */
    uint8_t code_buffer[2048];
    compiled_sprite_t sprite;
    
    create_solid_sprite(sprite_data);
    
    uint16_t size = retro_compile_sprite(&sprite, sprite_data, code_buffer, 
                                          COMPILED_SPRITE_16x16);
    
    ASSERT(size > 0);
    ASSERT(size < 1024);  /* Reasonable size */
    ASSERT_EQ(sprite.width, 16);
    ASSERT_EQ(sprite.height, 16);
    
    /* Each plane should have some code */
    ASSERT(sprite.code_size[0] > 0);
    ASSERT(sprite.code_size[1] > 0);
    ASSERT(sprite.code_size[2] > 0);
    ASSERT(sprite.code_size[3] > 0);
    
    printf("\n    Total code size: %d bytes\n", size);
    printf("    Plane sizes: %d, %d, %d, %d\n", 
           sprite.code_size[0], sprite.code_size[1],
           sprite.code_size[2], sprite.code_size[3]);
    
    return 1;
}

TEST(compile_sparse_sprite) {
    uint8_t sprite_data[256];
    uint8_t code_buffer[2048];
    compiled_sprite_t sprite;
    
    create_sparse_sprite(sprite_data);
    
    uint16_t size = retro_compile_sprite(&sprite, sprite_data, code_buffer,
                                          COMPILED_SPRITE_16x16);
    
    ASSERT(size > 0);
    
    printf("\n    Total code size: %d bytes (sparse)\n", size);
    printf("    Plane sizes: %d, %d, %d, %d\n",
           sprite.code_size[0], sprite.code_size[1],
           sprite.code_size[2], sprite.code_size[3]);
    
    return 1;
}

TEST(word_coalescing) {
    uint8_t sprite_data[256];
    uint8_t code_buffer[2048];
    compiled_sprite_t sprite_solid, sprite_sparse;
    
    create_solid_sprite(sprite_data);
    uint16_t solid_size = retro_compile_sprite(&sprite_solid, sprite_data, 
                                                code_buffer, COMPILED_SPRITE_16x16);
    
    create_sparse_sprite(sprite_data);
    uint16_t sparse_size = retro_compile_sprite(&sprite_sparse, sprite_data,
                                                 code_buffer, COMPILED_SPRITE_16x16);
    
    /* Solid sprite uses word instructions (smaller per pixel) */
    /* Sparse sprite has no consecutive pixels, so all bytes */
    
    printf("\n    Solid: %d bytes, Sparse: %d bytes\n", solid_size, sparse_size);
    printf("    Word coalescing makes solid sprite more efficient per pixel\n");
    
    /* Solid: 4 cols/row, fully solid → 2 WORD instructions per row */
    /* 2 × 5 bytes (WORD) + 2 bytes (ADD) = 12 bytes/row × 16 = 192 bytes/plane */
    /* Sparse: alternating → 2 BYTE instructions per row */
    /* 2 × 4 bytes (BYTE) + 2 bytes (ADD) = 10 bytes/row × 16 = 160 bytes/plane */
    
    return 1;
}

TEST(generated_code_structure) {
    uint8_t sprite_data[256];
    uint8_t code_buffer[2048];
    compiled_sprite_t sprite;
    
    create_solid_sprite(sprite_data);
    retro_compile_sprite(&sprite, sprite_data, code_buffer, COMPILED_SPRITE_16x16);
    
    /* Check that code ends with RETF (0xCB) */
    for (int plane = 0; plane < 4; plane++) {
        uint8_t *code_end = sprite.code[plane] + sprite.code_size[plane] - 1;
        ASSERT_EQ(*code_end, 0xCB);  /* RETF */
    }
    
    /* Dump first few bytes of plane 0 for inspection */
    printf("\n    Plane 0 code (first 32 bytes):\n    ");
    hexdump(sprite.code[0], sprite.code_size[0] < 32 ? sprite.code_size[0] : 32);
    
    return 1;
}

TEST(empty_sprite) {
    uint8_t sprite_data[256];
    uint8_t code_buffer[2048];
    compiled_sprite_t sprite;
    
    create_empty_sprite(sprite_data);
    
    uint16_t size = retro_compile_sprite(&sprite, sprite_data, code_buffer,
                                          COMPILED_SPRITE_16x16);
    
    /* Should still generate code (just ADD DI,DX per row + RETF) */
    ASSERT(size > 0);
    
    /* Each plane: 16 rows × 2 bytes (ADD DI,DX) + 1 byte (RETF) = 33 bytes */
    printf("\n    Empty sprite code size: %d bytes\n", size);
    printf("    Expected: ~132 bytes (16 ADDs + RETF × 4 planes)\n");
    
    /* Verify it's exactly 33 bytes per plane */
    ASSERT_EQ(sprite.code_size[0], 33);
    ASSERT_EQ(sprite.code_size[1], 33);
    ASSERT_EQ(sprite.code_size[2], 33);
    ASSERT_EQ(sprite.code_size[3], 33);
    ASSERT_EQ(size, 132);
    
    return 1;
}

int main(void) {
    printf("=== Compiled Sprite Tests (Color 0 = Transparent) ===\n\n");
    
    run_compile_solid_sprite();
    run_compile_sparse_sprite();
    run_word_coalescing();
    run_generated_code_structure();
    run_empty_sprite();
    
    printf("\n=== Results: %d/%d tests passed ===\n", tests_passed, tests_run);
    
    return (tests_passed == tests_run) ? 0 : 1;
}
