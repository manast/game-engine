/*
 * Unpacks every entry of PACKTEST.PAK with small and large work buffers, forwards
 * and backwards, and compares the results with the sums in PACKTEST.SUM. Then it
 * shows how long unpacking takes. tests/make_packtest.py writes both files.
 */

#include <conio.h>
#include <dos.h>
#include <fcntl.h>
#include <i86.h>
#include <stdio.h>
#include <string.h>
#include <retro/cpu.h>
#include <retro/pack.h>

#define MOST 64

static retro_pack_entry_t __far g_entries[MOST];
static uint32_t g_sums[MOST + 1];           /* the last one is for planar rows */
static uint8_t __far *g_work;
static uint8_t __far *g_out;

static uint32_t sum(const uint8_t __far *data, uint16_t size)
{
    uint32_t n = size;

    while (size--) n = n * 33 + *data++;
    return n;
}

/* PIT clocks since midnight; good to one BIOS tick when it is unlucky. */
static uint32_t clocks(void)
{
    uint32_t ticks;
    uint16_t count;

    _disable();
    outp(0x43, 0);
    count = inp(0x40);
    count |= (uint16_t)inp(0x40) << 8;
    ticks = *(volatile uint32_t __far *)MK_FP(0x40, 0x6C);
    _enable();
    return (ticks << 16) - count;
}

static int check(retro_pack_t *pack, uint16_t bytes, int backwards)
{
    uint16_t i;
    int bad = 0;

    retro_pack_begin(pack, g_work, bytes);
    for (i = 0; i < pack->count; i++) {
        uint16_t k = backwards ? pack->count - 1 - i : i;
        uint16_t size = retro_pack_load(pack, k, g_out);
        if (size != g_entries[k].size || sum(g_out, size) != g_sums[k]) {
            printf("entry %u is wrong, work %u%s\n", k, bytes,
                   backwards ? ", backwards" : "");
            bad = 1;
        }
    }
    return bad;
}

int main(void)
{
    static const uint16_t sizes[] = { RETRO_PACK_MIN_WORK, 5714, 9001, 24000, 65520 };
    retro_pack_t pack;
    unsigned segment, got;
    uint32_t start, spent = 0, bytes = 0;
    int file, bad = 0;
    uint16_t i;

    if (!retro_require_386()) return 1;
    if (_dos_allocmem(4095, &segment)) return 1;
    g_work = MK_FP(segment, 0);
    if (_dos_allocmem(4096, &segment)) return 1;
    g_out = MK_FP(segment, 0);
    outp(0x43, 0x34);                       /* count single clocks */
    outp(0x40, 0);
    outp(0x40, 0);
    if (_dos_open("PACKTEST.SUM", O_RDONLY, &file) ||
        _dos_read(file, g_sums, sizeof(g_sums), &got)) return 1;
    _dos_close(file);
    if (retro_pack_open(&pack, "NONE.PAK", g_entries, MOST) ||
        retro_pack_open(&pack, "PACKTEST.SUM", g_entries, MOST) ||
        retro_pack_open(&pack, "PACKTEST.PAK", g_entries, 3)) {
        printf("opened a file that it should not\n");
        bad = 1;
    }
    if (!retro_pack_open(&pack, "PACKTEST.PAK", g_entries, MOST)) {
        printf("no PACKTEST.PAK\n");
        return 1;
    }
    for (i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        bad |= check(&pack, sizes[i], 0);
        bad |= check(&pack, sizes[i], 1);
    }

    /* Damaged data and a read error give 0, and the next entry still works. */
    retro_pack_begin(&pack, g_work, 24000);
    g_entries[0].offset += 2;
    if (retro_pack_load(&pack, 0, g_out)) bad = 1, printf("took bad data\n");
    g_entries[0].offset -= 2;
    file = pack.file;
    pack.file = 99;
    if (retro_pack_load(&pack, 0, g_out)) bad = 1, printf("no read error\n");
    pack.file = file;
    if (!retro_pack_load(&pack, 0, g_out)) bad = 1, printf("stays broken\n");

    /* Entry 0 has 500 rows of 128 pixels. */
    start = clocks();
    retro_planar_rows(g_out, 128, 500);
    start = clocks() - start;
    if (sum(g_out, 64000U) != g_sums[pack.count]) {
        printf("planar rows are wrong\n");
        bad = 1;
    }
    printf("planar rows, 64000 bytes: %lu us\n", start * 838 / 1000);

    for (i = 0; i < pack.count; i++) {      /* the second time from memory */
        uint32_t from;
        if (g_entries[i].packed > 60000U) continue;
        retro_pack_begin(&pack, g_work, 65520U);
        retro_pack_load(&pack, i, g_out);
        from = clocks();
        retro_pack_load(&pack, i, g_out);
        from = clocks() - from;
        if (g_entries[i].size > 20000)
            printf("entry %u, %u -> %u bytes: %lu us\n", i, g_entries[i].packed,
                   g_entries[i].size, from * 838 / 1000);
        spent += from;
        bytes += g_entries[i].size;
    }
    printf("%lu bytes in %lu ms\n", bytes, spent * 838 / 1000000UL);
    retro_pack_close(&pack);
    outp(0x43, 0x36);
    outp(0x40, 0);
    outp(0x40, 0);
    printf(bad ? "FAILED\n" : "all right\n");
    return bad;
}
