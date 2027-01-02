/* Opaque edge cost for different tile geometries, independent of game art.
 * Use a mirrored horizontal ring or a vertical ring with interleaved tiles.
 * All tests include the map lookup, VGA setup and teardown. No page flips,
 * sprite work, map generation, timing of disk I/O or VBlank waits.
 */
#include <conio.h>
#include <dos.h>
#include <stdio.h>
#include <retro/cpu.h>
#include <retro/modex.h>

#define REPEATS  12
#define TRIALS   7
#define SLOTS    128
#define SHAPES   9
#define VRAM     ((volatile uint8_t __far *)MK_FP(0xA000, 0))

static const uint8_t heights[] = { 8, 16, 18 };
static const uint16_t horizontal[] = { 72, 124, 128, 136, 144, 160, 168, 176, 192, 200 };
static const uint16_t vertical[] = { 320, 336, 352, 384 };
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
static uint16_t offsets[SLOTS];
static uint8_t ids[96 + REPEATS];
static uint32_t samples[2 * SHAPES][COUNT(horizontal)][2];

void bench_edge(const uint8_t __far *map, const uint16_t __far *source,
                uint16_t dest, uint16_t count, uint16_t shape);
#pragma aux bench_edge parm caller [] modify [ax cx dx]

/* shape = layout * 9 + width index * 3 + height index, as in the ASM table. */
static unsigned width(unsigned shape)  { return 4U << ((shape % SHAPES) / 3); }
static unsigned height(unsigned shape) { return heights[shape % 3]; }

static void timer(uint8_t mode)
{
    outp(0x43, mode);
    outp(0x40, 0);
    outp(0x40, 0);
}

/* PIT mode 2, original BIOS tick frequency, including batches over 55 ms. */
static uint32_t ticks(void)
{
    volatile uint16_t __far *bios = MK_FP(0x40, 0x6C);
    uint16_t before, count;
    do {
        before = *bios;
        outp(0x43, 0);
        count = inp(0x40);
        count |= (uint16_t)inp(0x40) << 8;
    } while (before != *bios);
    return ((uint32_t)before << 16) + (uint16_t)(0 - count);
}

static uint8_t pixel(unsigned tile, unsigned row, unsigned col, unsigned plane)
{
    return (uint8_t)(tile * 73 + row * 17 + col * 11 + plane * 37 + 1);
}

static void prepare(unsigned shape)
{
    unsigned v = shape >= SHAPES, w = width(shape) / 4, h = height(shape);
    unsigned i, p, y, x, stride = v ? 256 : w;
    for (i = 0; i < SLOTS; i++) {
        /* Columns 0..95 are available for the vertical page. A horizontal
         * page including any bottom padding ends below 0x9000. */
        offsets[i] = v ? 96 + (i % (160 / w)) * w + (i / (160 / w)) * h * 256
                       : 0x9000U + i * w * h;
    }
    for (p = 0; p < 4; p++) {
        outpw(0x3C4, (0x100U << p) | 2);
        for (i = 0; i < SLOTS; i++) {
            for (y = 0; y < h; y++) {
                for (x = 0; x < w; x++)
                    VRAM[offsets[i] + y * stride + x] = pixel(i, y, x, p);
            }
        }
    }
    outpw(0x3C4, 0x0F02);
}

/* Last mirrored column or an aligned vertical row within the page. */
static unsigned destination(unsigned shape)
{
    return shape >= SHAPES ? 0x8000U : 84 - width(shape) / 4;
}

static int verify(unsigned shape, unsigned count, unsigned dst)
{
    unsigned v = shape >= SHAPES, w = width(shape) / 4, h = height(shape);
    unsigned i, p, y, x;
    bench_edge(ids, offsets, dst, count, shape);
    for (p = 0; p < 4; p++) {
        outpw(0x3CE, (p << 8) | 4);
        for (i = 0; i < count; i++) {
            for (y = 0; y < h; y++) {
                unsigned row = v ? dst + y * 256 + i * w : dst + (i * h + y) * 168;
                for (x = 0; x < w; x++) {
                    uint8_t value = pixel(ids[i], y, x, p);
                    if (VRAM[row + x] != value || (!v && VRAM[row + x + 84] != value))
                        return 0;
                }
            }
        }
    }
    outpw(0x3CE, 4);
    return 1;
}

static uint32_t measure(unsigned shape, unsigned count)
{
    uint32_t times[TRIALS], elapsed;
    unsigned i, j, dst = destination(shape);
    for (i = 0; i < TRIALS; i++) {
        uint32_t start = ticks();
        for (j = 0; j < REPEATS; j++)
            bench_edge(ids + j, offsets, dst, count, shape);
        elapsed = ticks() - start;
        for (j = i; j && times[j-1] > elapsed; j--) times[j] = times[j-1];
        times[j] = elapsed;
    }
    return times[TRIALS/2];
}

/* Keep the product wide even on a slow VGA card. Conversion happens
 * in text mode, outside all timed sections. */
static uint32_t us100(uint32_t t)
{
    const uint32_t rate = 1193182UL * REPEATS;
    return (uint32_t)(((uint64_t)t * 100000000UL + rate / 2) / rate);
}

static int test(void)
{
    unsigned s, i;
    for (i = 0; i < COUNT(ids); i++) ids[i] = (uint8_t)((i * 43 + 17) % SLOTS);
    for (s = 0; s < SHAPES * 2; s++) {
        unsigned v = s >= SHAPES, n = v ? COUNT(vertical) : COUNT(horizontal);
        unsigned tile = v ? width(s) : height(s);
        unsigned step = v ? height(s) : width(s);
        retro_modex_set_stride(v ? 256 : 168);
        prepare(s);
        for (i = 0; i < n; i++) {
            unsigned span = v ? vertical[i] : horizontal[i];
            unsigned count = (span + tile - 1) / tile;
            /* With two pixels of travel per page update, an edge can be
             * spread across step/2 updates if the game reserves lookahead. */
            unsigned group = (count + step/2 - 1) / (step/2);
            if (!verify(s, count, destination(s))) return s + 1;
            /* Also check each interleaved shape across the 64 KiB wrap. */
            if (v && !verify(s, count, 0xFC00U)) return s + 1;
            samples[s][i][0] = measure(s, count);
            samples[s][i][1] = measure(s, group);
        }
    }
    return 0;
}

static int report(void)
{
    FILE *f = fopen("TILES.CSV", "w");
    unsigned s, i;
    if (!f) return 1;
    fprintf(f, "axis,width,height,span,edge_us,us_per_pixel,group_us\n");
    puts("Tile     H160 edge    H us/px    V320 edge    V us/px");
    for (s = 0; s < SHAPES; s++) {
        unsigned v;
        printf("%2ux%-2u", width(s), height(s));
        for (v = 0; v < 2; v++) {
            unsigned n = v ? COUNT(vertical) : COUNT(horizontal);
            unsigned step = v ? height(s) : width(s);
            for (i = 0; i < n; i++) {
                unsigned span = v ? vertical[i] : horizontal[i];
                uint32_t *r = samples[s + v * SHAPES][i];
                uint32_t a = us100(r[0]), b = (a + step/2) / step, c = us100(r[1]);
                fprintf(f, "%c,%u,%u,%u,%lu.%02lu,%lu.%02lu,%lu.%02lu\n",
                        v ? 'V' : 'H', width(s), height(s), span,
                        a/100, a%100, b/100, b%100, c/100, c%100);
                if (span == (v ? 320 : 160))
                    printf("%9lu.%02lu%8lu.%02lu", a/100, a%100, b/100, b%100);
            }
        }
        puts("");
    }
    if (ferror(f)) {
        fclose(f);
        return 1;
    }
    return fclose(f) != 0;
}

int main(void)
{
    int failed;
    if (!retro_require_386()) return 1;
    if (retro_modex_init_ex(200, 168, NULL) != RETRO_MODEX_OK) return 1;
    timer(0x34);
    failed = test();
    timer(0x36);
    retro_modex_shutdown();
    if (failed) {
        printf("VGA pixel mismatch in layout %d\n", failed - 1);
        return 1;
    }
    if (report()) {
        puts("Could not write TILES.CSV");
        return 1;
    }
    puts("All VGA readbacks passed. Full results in TILES.CSV");
    return 0;
}
