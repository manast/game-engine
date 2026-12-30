/**
 * @file test_compiled_sprite.c
 * @brief Runs generated sprite code in a tiny interpreter and compares the
 *        result with the source pixels.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <retro/compiled_sprite.h>

static uint8_t g_vram[65536], g_hits[65536];
static uint8_t g_code[60000], g_pixels[64 * 64];
static uint32_t g_writes;

/* Only what the generator emits: MOV [DI+disp],imm / ADD DI,imm16 / POP DI, RETF. */
static int run(const uint8_t *code, uint16_t di)
{
    for (;;) {
        int size = 2, i;
        uint16_t at = di;

        if (code[0] == 0x5F && code[1] == 0xCB) return 1;
        if (code[0] == 0x81 && code[1] == 0xC7) {
            di += code[2] | code[3] << 8;
            code += 4;
            continue;
        }
        if (*code == 0x66) { size = 4; code++; }
        if (*code == 0xC6 && size == 2) size = 1;
        else if (*code != 0xC7) return 0;
        code++;
        if (*code == 0x05) { code++; }
        else if (*code == 0x45) { at += (int8_t)code[1]; code += 2; }
        else if (*code == 0x85) { at += code[1] | code[2] << 8; code += 3; }
        else return 0;
        for (i = 0; i < size; i++) {
            g_vram[(uint16_t)(at + i)] = *code++;
            g_hits[(uint16_t)(at + i)]++;
        }
        g_writes++;
    }
}

static int check(int width, int height, int stride, int density)
{
    int row_bytes = (width + 3) / 4;
    int plane, row, col;
    const retro_compiled_sprite_t *sprite = (const void *)g_code;
    uint16_t size;

    for (row = 0; row < row_bytes * 4 * height; row++) {
        g_pixels[row] = rand() % 100 < density ? 1 + rand() % 255 : 0;
    }
    memset(g_code, 0xEE, sizeof(g_code));
    size = retro_compile_sprite(g_code, sizeof(g_code), g_pixels,
                                width, height, stride);
    if (!size || (size & 1) || g_code[size] != 0xEE) return 0;

    for (plane = 0; plane < 4; plane++) {
        uint16_t dest = 1000;
        long lit = 0, hit = 0;

        memset(g_vram, 0, sizeof(g_vram));
        memset(g_hits, 0, sizeof(g_hits));
        if (!run(g_code + sprite->entry[plane], dest)) return 0;
        for (row = 0; row < height; row++) {
            for (col = 0; col < row_bytes; col++) {
                uint8_t want = g_pixels[(row * 4 + plane) * row_bytes + col];
                uint16_t at = dest + row * stride + col;
                if (g_vram[at] != want || g_hits[at] != (want != 0)) return 0;
                lit += want != 0;
            }
        }
        for (row = 0; row < 65536; row++) hit += g_hits[row];
        if (hit != lit) return 0;
    }
    return 1;
}

int main(void)
{
    static const int sizes[][2] = {
        {1, 1}, {8, 8}, {12, 12}, {16, 16}, {24, 20}, {32, 32}, {64, 64}
    };
    static const int strides[] = { 80, 84, 168, 256 };
    int tests = 0, i, j, density;
    uint16_t full;

    for (i = 0; i < 7; i++) {
        for (j = 0; j < 4; j++) {
            for (density = 0; density <= 100; density += 10) {
                tests++;
                if (!check(sizes[i][0], sizes[i][1], strides[j], density)) {
                    printf("FAIL: %dx%d stride %d density %d\n", sizes[i][0],
                           sizes[i][1], strides[j], density);
                    return 1;
                }
            }
        }
    }

    /* A solid 16x16 sprite is one 32-bit write per plane and row. */
    g_writes = 0;
    check(16, 16, 84, 100);
    if (g_writes != 64) {
        printf("FAIL: solid 16x16 took %u writes\n", (unsigned)g_writes);
        return 1;
    }

    /* Every smaller buffer must be refused, never overrun. */
    full = retro_compile_sprite(g_code, sizeof(g_code), g_pixels, 16, 16, 84);
    for (i = 0; i < full; i++) {
        uint16_t size;
        memset(g_code, 0xEE, sizeof(g_code));
        size = retro_compile_sprite(g_code, i, g_pixels, 16, 16, 84);
        if (size > i || g_code[i] != 0xEE) {
            printf("FAIL: %d byte buffer\n", i);
            return 1;
        }
    }
    printf("PASS: %d compiled sprites\n", tests);
    return 0;
}
