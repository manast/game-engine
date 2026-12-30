/*
 * Mode X RAM sprite batch benchmark.
 *
 * Compares the current split one-plane ASM dispatch with the older
 * monolithic four-plane ASM entry using identical descriptor lists.
 * Results are written to BATCH.LOG so the benchmark can run unattended.
 */

#include <conio.h>
#include <dos.h>
#include <stdio.h>
#include <stdint.h>

#include <retro/compiled_sprite.h>
#include <retro/modex.h>
#include <retro/modex_sprite_blit.h>
#include <retro/sprite_batch.h>
#include <retro/sprite_load.h>

#define PIT_CHANNEL_0 0x40
#define PIT_COMMAND   0x43
#define PIT_MODE_2    0x34
#define PIT_MODE_3    0x36
#define SCREEN_STRIDE 256
#define MAX_SPRITES   16
#define SAMPLES       64
#define OPAQUE_TEST_COUNT 4
#define OPAQUE_TEST_CACHE 0x00C0
#define OPAQUE_TEST_BYTE  8
#define OPAQUE_VRAM_ROW   2
#define OPAQUE_RAM_ROW    82
#define COLOR0_RAM_ROW    154
#define OPAQUE_ROW_STEP   18

static retro_batch_draw_ram_precise_desc_t g_descriptors[MAX_SPRITES];
static retro_batch_bg_ram_desc_t g_bg_descriptors[MAX_SPRITES];
static retro_batch_bg_vram_desc_t g_bg_vram_descriptors[MAX_SPRITES];
static uint8_t __far g_sprite[256];
static uint8_t __far g_opaque_sprite[16][16];
static uint8_t __far g_compiled[2048];
static uint8_t __far g_list_memory[RETRO_DRAW_LIST_BYTES(MAX_SPRITES)];
static retro_draw_list_t g_list;
static retro_sprite_batch_entry_t g_opaque_vram_entries[OPAQUE_TEST_COUNT];
static retro_sprite_batch_entry_ram_t
    g_opaque_ram_entries[OPAQUE_TEST_COUNT + 1];
static uint8_t __far
    g_backgrounds[MAX_SPRITES][RETRO_SPRITE_BG_RAM_BYTES];
static uint8_t __far *g_vram = (uint8_t __far *)0xA0000000UL;
static const uint8_t g_clip_top[OPAQUE_TEST_COUNT] = { 0, 1, 2, 3 };
static const uint8_t g_clip_bottom[OPAQUE_TEST_COUNT] = { 0, 2, 1, 0 };

static uint16_t read_pit(void)
{
    uint16_t count;

    outp(PIT_COMMAND, 0x00);
    count = inp(PIT_CHANNEL_0);
    count |= (uint16_t)inp(PIT_CHANNEL_0) << 8;
    return count;
}

/*
 * Mode 2 counts down by one, so a reading is one 0.838 us tick. The BIOS
 * leaves many machines in mode 3, which counts down by two.
 */
static void set_timer_mode(uint8_t command)
{
    _disable();
    outp(PIT_COMMAND, command);
    outp(PIT_CHANNEL_0, 0);
    outp(PIT_CHANNEL_0, 0);
    _enable();
}

static uint16_t elapsed_ticks(uint16_t start, uint16_t end)
{
    return (uint16_t)(start - end);
}

static void build_sparse_sprite(void)
{
    uint16_t row;
    uint16_t pixel;

    for (row = 0; row < 16; row++) {
        for (pixel = 0; pixel < 16; pixel++) {
            uint8_t visible = (uint8_t)(
                (row >= 3 && row <= 13 && pixel >= 5 && pixel <= 10) ||
                (row >= 8 && row <= 11 && pixel >= 1 && pixel <= 14));
            g_sprite[row * 16 + pixel] = visible
                ? (uint8_t)(32 + ((row + pixel) & 7))
                : 0;
        }
    }
}

static uint8_t opaque_test_pixel(uint8_t row, uint8_t pixel)
{
    if (((row + pixel * 3) & 7) == 0) return 0;
    return (uint8_t)(1 + ((row * 29 + pixel * 13) & 0x7F));
}

static void build_opaque_test_sprite(void)
{
    uint8_t row;
    uint8_t pixel;

    for (row = 0; row < 16; row++) {
        for (pixel = 0; pixel < 16; pixel++) {
            g_opaque_sprite[row][pixel] = opaque_test_pixel(row, pixel);
        }
    }
}

static uint16_t opaque_test_dest(uint16_t first_row, uint16_t index)
{
    return (uint16_t)(
        (first_row + index * OPAQUE_ROW_STEP) * SCREEN_STRIDE +
        OPAQUE_TEST_BYTE);
}

static void fill_test_span(uint16_t dest)
{
    uint16_t plane;
    uint16_t row;
    uint16_t column;

    for (plane = 0; plane < 4; plane++) {
        modex_set_plane_read_write(plane);
        for (row = 0; row < 16; row++) {
            uint16_t address = (uint16_t)(dest + row * SCREEN_STRIDE);
            for (column = 0; column < 5; column++) {
                g_vram[address + column] = (uint8_t)(0xD0 + plane);
            }
        }
    }
    modex_restore_all_planes();
}

static int verify_test_span(uint16_t dest, uint8_t x_offset,
                            uint8_t source_first_row, uint8_t rows,
                            uint8_t color0_transparent)
{
    uint16_t plane;
    uint16_t row;
    uint16_t column;

    for (plane = 0; plane < 4; plane++) {
        uint8_t sentinel = (uint8_t)(0xD0 + plane);

        modex_set_plane_read_write(plane);
        for (row = 0; row < 16; row++) {
            uint16_t address = (uint16_t)(dest + row * SCREEN_STRIDE);

            for (column = 0; column < 5; column++) {
                int16_t source_x = (int16_t)(column * 4 + plane) - x_offset;
                uint8_t expected = sentinel;

                if (row < rows && source_x >= 0 && source_x < 16) {
                    uint8_t pixel = opaque_test_pixel(
                        (uint8_t)(source_first_row + row),
                        (uint8_t)source_x);
                    if (!color0_transparent || pixel != 0) expected = pixel;
                }
                if (g_vram[address + column] != expected) {
                    modex_restore_all_planes();
                    return 0;
                }
            }
        }
    }

    modex_restore_all_planes();
    return 1;
}

static int validate_opaque_vram_draw(void)
{
    retro_sprite_batch_t batch;
    uint16_t index;

    modex_upload_sprite_16x16_opaque_strided(
        OPAQUE_TEST_CACHE, g_opaque_sprite, SCREEN_STRIDE);
    retro_sprite_batch_init(&batch, g_opaque_vram_entries,
                            OPAQUE_TEST_COUNT, SCREEN_STRIDE, 5);

    for (index = 0; index < OPAQUE_TEST_COUNT; index++) {
        uint16_t dest = opaque_test_dest(OPAQUE_VRAM_ROW, index);

        fill_test_span(dest);
        if (!retro_sprite_batch_add_opaque(
                &batch, 0, dest, 0, OPAQUE_TEST_CACHE,
                (uint8_t)index, BATCH_DRAW)) return 0;
    }

    retro_sprite_batch_execute_draw(&batch);
    for (index = 0; index < OPAQUE_TEST_COUNT; index++) {
        if (!verify_test_span(
                opaque_test_dest(OPAQUE_VRAM_ROW, index),
                (uint8_t)index, 0, 16, 0)) return 0;
    }
    return 1;
}

static int validate_opaque_ram_draw(int *color0_valid)
{
    retro_sprite_batch_t batch;
    retro_sprite_batch_entry_t unused_vram_entry;
    uint16_t index;
    uint16_t color0_dest = (uint16_t)(
        COLOR0_RAM_ROW * SCREEN_STRIDE + OPAQUE_TEST_BYTE);

    retro_sprite_batch_init(&batch, &unused_vram_entry,
                            1, SCREEN_STRIDE, 5);
    retro_sprite_batch_init_ram(
        &batch, g_opaque_ram_entries, OPAQUE_TEST_COUNT + 1);

    fill_test_span(color0_dest);
    if (!retro_sprite_batch_add_ram_clipped(
            &batch, 0, color0_dest, g_backgrounds[0],
            (uint8_t __far *)g_opaque_sprite, 2,
            BATCH_DRAW, 0, 0)) return 0;

    for (index = 0; index < OPAQUE_TEST_COUNT; index++) {
        uint16_t dest = opaque_test_dest(OPAQUE_RAM_ROW, index);

        fill_test_span(dest);
        if (!retro_sprite_batch_add_ram_clipped(
            &batch, 0, dest, g_backgrounds[index + 1],
                (uint8_t __far *)g_opaque_sprite, (uint8_t)index,
                BATCH_DRAW | BATCH_OPAQUE,
                g_clip_top[index], g_clip_bottom[index])) return 0;
    }

    retro_sprite_batch_execute_draw(&batch);
    *color0_valid = verify_test_span(color0_dest, 2, 0, 16, 1);

    for (index = 0; index < OPAQUE_TEST_COUNT; index++) {
        uint8_t rows = (uint8_t)(
            16 - g_clip_top[index] - g_clip_bottom[index]);
        if (!verify_test_span(
                opaque_test_dest(OPAQUE_RAM_ROW, index),
                (uint8_t)index, g_clip_top[index], rows, 0)) return 0;
    }
    return 1;
}

static uint8_t read_vram_pixel(uint16_t dest, uint16_t x)
{
    uint8_t pixel;

    modex_set_plane_read_write((uint8_t)(x & 3));
    pixel = g_vram[dest + (x >> 2)];
    modex_restore_all_planes();
    return pixel;
}

/* Two sprites at one position, one opaque and one masked: the sprite added
 * last must be in front, whichever kind it is. */
static int validate_add_order(void)
{
    static uint8_t __far masked[256];
    static uint8_t __far opaque[256];
    retro_sprite_batch_t batch;
    retro_sprite_batch_entry_t unused_vram_entry;
    uint16_t dest = opaque_test_dest(OPAQUE_VRAM_ROW, 0);
    uint16_t i;
    uint8_t masked_last;

    for (i = 0; i < 256; i++) {
        masked[i] = 0x11;
        opaque[i] = 0x22;
    }
    masked[0] = 0;

    for (masked_last = 0; masked_last < 2; masked_last++) {
        retro_sprite_batch_init(&batch, &unused_vram_entry,
                                1, SCREEN_STRIDE, 5);
        retro_sprite_batch_init_ram(&batch, g_opaque_ram_entries, 2);
        for (i = 0; i < 2; i++) {
            uint8_t is_masked = (uint8_t)(i == masked_last);
            if (!retro_sprite_batch_add_ram(
                    &batch, 0, dest, g_backgrounds[i],
                    is_masked ? masked : opaque, 0,
                    is_masked ? BATCH_DRAW : BATCH_DRAW | BATCH_OPAQUE)) {
                return 0;
            }
        }
        retro_sprite_batch_execute_draw(&batch);
        if (read_vram_pixel(dest, 0) != 0x22) return 0;
        if (read_vram_pixel(dest, 5) != (masked_last ? 0x11 : 0x22)) return 0;
    }
    return 1;
}

/* Compiled sprites, whole and clipped, must match the pixel path. */
static int validate_compiled(void)
{
    retro_sprite_batch_t batch;
    retro_sprite_batch_entry_t unused_vram_entry;
    uint16_t index;

    if (!retro_compile_sprite(g_compiled, sizeof(g_compiled),
                              (uint8_t __far *)g_opaque_sprite, 16, 16,
                              SCREEN_STRIDE)) return 0;
    retro_sprite_batch_init(&batch, &unused_vram_entry,
                            1, SCREEN_STRIDE, 5);
    retro_sprite_batch_init_ram(&batch, g_opaque_ram_entries,
                                OPAQUE_TEST_COUNT);
    for (index = 0; index < OPAQUE_TEST_COUNT; index++) {
        uint16_t dest = opaque_test_dest(OPAQUE_RAM_ROW, index);

        fill_test_span(dest);
        if (!retro_sprite_batch_add_ram_clipped(
                &batch, 0, dest, g_backgrounds[index], g_compiled,
                (uint8_t)(3 - index), BATCH_DRAW | BATCH_COMPILED,
                g_clip_top[index], g_clip_bottom[index])) return 0;
    }
    retro_sprite_batch_execute_draw(&batch);
    for (index = 0; index < OPAQUE_TEST_COUNT; index++) {
        uint8_t rows = (uint8_t)(
            16 - g_clip_top[index] - g_clip_bottom[index]);
        if (!verify_test_span(opaque_test_dest(OPAQUE_RAM_ROW, index),
                              (uint8_t)(3 - index), g_clip_top[index],
                              rows, 1)) return 0;
    }
    return 1;
}

/* An oversized buffer must report "full" at the limit, not drop sprites. */
static int validate_capacity_limit(void)
{
    static retro_sprite_batch_entry_ram_t __far
        entries[RETRO_SPRITE_BATCH_MAX + 4];
    retro_sprite_batch_t batch;
    retro_sprite_batch_entry_t unused_vram_entry;
    uint16_t dest = opaque_test_dest(OPAQUE_VRAM_ROW, 0);
    uint16_t added = 0;
    uint16_t i;

    retro_sprite_batch_init(&batch, &unused_vram_entry,
                            1, SCREEN_STRIDE, 5);
    retro_sprite_batch_init_ram(&batch, entries,
                                RETRO_SPRITE_BATCH_MAX + 4);
    fill_test_span(dest);
    for (i = 0; i < RETRO_SPRITE_BATCH_MAX + 4; i++) {
        /* Only the last accepted sprite is drawn over the test span. */
        uint16_t target = i == RETRO_SPRITE_BATCH_MAX - 1 ? dest : 0xE000;
        added += retro_sprite_batch_add_ram(
            &batch, 0, target, g_backgrounds[0],
            (uint8_t __far *)g_opaque_sprite, 0, BATCH_DRAW | BATCH_OPAQUE);
    }
    retro_sprite_batch_execute_draw(&batch);
    return added == RETRO_SPRITE_BATCH_MAX &&
           verify_test_span(dest, 0, 0, 16, 0);
}

static void setup_descriptors(uint16_t count, uint8_t mixed_offsets)
{
    uint16_t index;

    for (index = 0; index < count; index++) {
        uint16_t column = index & 3;
        uint16_t row = index >> 2;

        g_descriptors[index].dest_vram =
            (uint16_t)(0x0200 + column * 6 + row * 20 * SCREEN_STRIDE);
        g_descriptors[index].x_offset = mixed_offsets
            ? (uint8_t)(index & 3)
            : 0;
        g_descriptors[index].rows = 0;
        g_descriptors[index].src_ram = g_sprite;
        g_bg_descriptors[index].screen_vram =
            g_descriptors[index].dest_vram;
        g_bg_descriptors[index].rows = 16;
        g_bg_descriptors[index].scratch_ram = g_backgrounds[index];
        g_bg_descriptors[index].row_bytes =
            g_descriptors[index].x_offset == 0 ? 4 : 5;
        g_bg_vram_descriptors[index].screen_vram =
            g_descriptors[index].dest_vram;
        g_bg_vram_descriptors[index].scratch_vram =
            (uint16_t)(0x0080 + index * 5);
        g_bg_vram_descriptors[index].rows = 16;
        g_bg_vram_descriptors[index].row_bytes =
            g_bg_descriptors[index].row_bytes;
    }
}

static void set_background_widths(uint16_t count, uint8_t force_precise)
{
    uint16_t index;

    for (index = 0; index < count; index++) {
        g_bg_descriptors[index].row_bytes =
            force_precise || g_descriptors[index].x_offset != 0 ? 5 : 4;
        g_bg_vram_descriptors[index].row_bytes =
            g_bg_descriptors[index].row_bytes;
    }
}

static void restore_backgrounds(uint16_t count)
{
    modex_batch_restore_bg_ram(
        (retro_batch_bg_ram_desc_t __far *)g_bg_descriptors,
        count, SCREEN_STRIDE);
}

static void save_backgrounds(uint16_t count)
{
    modex_batch_save_bg_ram(
        (retro_batch_bg_ram_desc_t __far *)g_bg_descriptors,
        count, SCREEN_STRIDE);
}

static void restore_backgrounds_vram(uint16_t count)
{
    modex_set_write_mode_1();
    modex_batch_restore_save_bg_vram_no_mode(
        (retro_batch_bg_vram_desc_t __far *)g_bg_vram_descriptors,
        count, (retro_batch_bg_vram_desc_t __far *)g_bg_vram_descriptors,
        0, SCREEN_STRIDE);
    modex_restore_write_mode_0();
}

static void save_backgrounds_vram(uint16_t count)
{
    modex_set_write_mode_1();
    modex_batch_restore_save_bg_vram_no_mode(
        (retro_batch_bg_vram_desc_t __far *)g_bg_vram_descriptors,
        0, (retro_batch_bg_vram_desc_t __far *)g_bg_vram_descriptors,
        count, SCREEN_STRIDE);
    modex_restore_write_mode_0();
}

static int validate_background_width(uint16_t row_bytes)
{
    retro_batch_bg_ram_desc_t descriptor;
    uint16_t plane;
    uint16_t row;
    uint16_t column;

    descriptor.screen_vram = 0x0200;
    descriptor.rows = 16;
    descriptor.scratch_ram = g_backgrounds[0];
    descriptor.row_bytes = row_bytes;

    for (plane = 0; plane < 4; plane++) {
        modex_set_plane_read_write(plane);
        for (row = 0; row < 16; row++) {
            uint16_t address = (uint16_t)(
                descriptor.screen_vram + row * SCREEN_STRIDE);
            for (column = 0; column < 5; column++) {
                g_vram[address + column] = (uint8_t)(
                    plane * 32 + row + column + 1);
            }
        }
    }

    modex_batch_save_bg_ram(
        (retro_batch_bg_ram_desc_t __far *)&descriptor,
        1, SCREEN_STRIDE);

    for (plane = 0; plane < 4; plane++) {
        modex_set_plane_read_write(plane);
        for (row = 0; row < 16; row++) {
            uint16_t address = (uint16_t)(
                descriptor.screen_vram + row * SCREEN_STRIDE);
            for (column = 0; column < 5; column++) {
                g_vram[address + column] = (uint8_t)(0xD0 + plane);
            }
        }
    }

    modex_batch_restore_bg_ram(
        (retro_batch_bg_ram_desc_t __far *)&descriptor,
        1, SCREEN_STRIDE);

    for (plane = 0; plane < 4; plane++) {
        modex_set_plane_read_write(plane);
        for (row = 0; row < 16; row++) {
            uint16_t address = (uint16_t)(
                descriptor.screen_vram + row * SCREEN_STRIDE);
            for (column = 0; column < 5; column++) {
                uint8_t expected = column < row_bytes
                    ? (uint8_t)(plane * 32 + row + column + 1)
                    : (uint8_t)(0xD0 + plane);
                if (g_vram[address + column] != expected) {
                    modex_restore_all_planes();
                    return 0;
                }
            }
        }
    }

    modex_restore_all_planes();
    return 1;
}

static int validate_vram_background_width(uint16_t row_bytes)
{
    retro_batch_bg_vram_desc_t descriptor;
    uint16_t plane;
    uint16_t row;
    uint16_t column;

    descriptor.screen_vram = 0x0200;
    descriptor.scratch_vram = 0x0080;
    descriptor.rows = 16;
    descriptor.row_bytes = row_bytes;

    for (plane = 0; plane < 4; plane++) {
        modex_set_plane_read_write(plane);
        for (row = 0; row < 16; row++) {
            uint16_t address = (uint16_t)(
                descriptor.screen_vram + row * SCREEN_STRIDE);
            for (column = 0; column < 5; column++) {
                g_vram[address + column] = (uint8_t)(
                    plane * 32 + row + column + 1);
            }
        }
    }

    modex_set_write_mode_1();
    modex_batch_restore_save_bg_vram_no_mode(
        (retro_batch_bg_vram_desc_t __far *)&descriptor, 0,
        (retro_batch_bg_vram_desc_t __far *)&descriptor, 1,
        SCREEN_STRIDE);
    modex_restore_write_mode_0();

    for (plane = 0; plane < 4; plane++) {
        modex_set_plane_read_write(plane);
        for (row = 0; row < 16; row++) {
            uint16_t address = (uint16_t)(
                descriptor.screen_vram + row * SCREEN_STRIDE);
            for (column = 0; column < 5; column++) {
                g_vram[address + column] = (uint8_t)(0xD0 + plane);
            }
        }
    }

    modex_set_write_mode_1();
    modex_batch_restore_save_bg_vram_no_mode(
        (retro_batch_bg_vram_desc_t __far *)&descriptor, 1,
        (retro_batch_bg_vram_desc_t __far *)&descriptor, 0,
        SCREEN_STRIDE);
    modex_restore_write_mode_0();

    for (plane = 0; plane < 4; plane++) {
        modex_set_plane_read_write(plane);
        for (row = 0; row < 16; row++) {
            uint16_t address = (uint16_t)(
                descriptor.screen_vram + row * SCREEN_STRIDE);
            for (column = 0; column < 5; column++) {
                uint8_t expected = column < row_bytes
                    ? (uint8_t)(plane * 32 + row + column + 1)
                    : (uint8_t)(0xD0 + plane);
                if (g_vram[address + column] != expected) {
                    modex_restore_all_planes();
                    return 0;
                }
            }
        }
    }

    modex_restore_all_planes();
    return 1;
}

static void draw_split(uint16_t count)
{
    uint16_t plane;

    for (plane = 0; plane < 4; plane++) {
        modex_set_plane_read_write(plane);
        modex_batch_draw_ram_one_plane(
            (retro_batch_draw_ram_precise_desc_t __far *)g_descriptors,
            count, SCREEN_STRIDE, 16, plane);
    }
    modex_restore_all_planes();
}

static void draw_monolithic(uint16_t count)
{
    modex_batch_draw_color0_ram_clipped(
        (retro_batch_draw_ram_precise_desc_t __far *)g_descriptors,
        count, SCREEN_STRIDE, 16);
}

static void draw_compiled(uint16_t count)
{
    (void)count;                    /* the list knows its length */
    modex_draw_list(&g_list);
}

static uint32_t measure(void (*draw)(uint16_t), uint16_t count)
{
    uint32_t total = 0;
    uint16_t sample;

    draw(count);
    for (sample = 0; sample < SAMPLES; sample++) {
        uint16_t start = read_pit();
        uint16_t end;

        draw(count);
        end = read_pit();
        total += elapsed_ticks(start, end);
    }
    return total;
}

static void report_case(FILE *log, uint16_t count, uint8_t mixed_offsets)
{
    uint32_t split_ticks;
    uint32_t monolithic_ticks;
    uint32_t restore_ticks;
    uint32_t save_ticks;
    uint32_t complete_ticks;
    uint32_t restore_forced_ticks;
    uint32_t save_forced_ticks;
    uint32_t complete_forced_ticks;
    uint32_t restore_vram_ticks;
    uint32_t save_vram_ticks;
    uint32_t compiled_ticks;
    uint32_t gain;
    uint32_t ratio;
    uint16_t index;

    setup_descriptors(count, mixed_offsets);
    set_background_widths(count, 1);
    restore_forced_ticks = measure(restore_backgrounds, count);
    save_forced_ticks = measure(save_backgrounds, count);

    set_background_widths(count, 0);
    restore_ticks = measure(restore_backgrounds, count);
    save_ticks = measure(save_backgrounds, count);
    split_ticks = measure(draw_split, count);
    monolithic_ticks = measure(draw_monolithic, count);
    retro_draw_list_init(&g_list, g_list_memory, MAX_SPRITES);
    for (index = 0; index < count; index++) {
        retro_draw_list_add(&g_list,
                            (retro_compiled_sprite_t __far *)g_compiled,
                            g_descriptors[index].dest_vram,
                            g_descriptors[index].x_offset);
    }
    compiled_ticks = measure(draw_compiled, count);
    /* Add the phases instead of timing them together: a full frame of 16
     * sprites can outlast the 16-bit timer. */
    complete_ticks = restore_ticks + save_ticks + split_ticks;
    complete_forced_ticks =
        restore_forced_ticks + save_forced_ticks + split_ticks;
    restore_vram_ticks = measure(restore_backgrounds_vram, count);
    save_vram_ticks = measure(save_backgrounds_vram, count);
    gain = complete_forced_ticks > complete_ticks
        ? ((complete_forced_ticks - complete_ticks) * 100UL) /
            complete_forced_ticks
        : 0;
    ratio = split_ticks == 0
        ? 0
        : (monolithic_ticks * 100UL) / split_ticks;

    fprintf(log, "%2u sprites, %-7s: restore=%5lu/%5lu save=%5lu/%5lu "
             "vram=%5lu/%5lu total=%5lu/%5lu gain=%2lu%% "
             "draw=%5lu mono=%3lu%% compiled=%5lu\n",
            count,
            mixed_offsets ? "mixed" : "aligned",
            restore_ticks / SAMPLES,
            restore_forced_ticks / SAMPLES,
            save_ticks / SAMPLES,
            save_forced_ticks / SAMPLES,
            restore_vram_ticks / SAMPLES,
            save_vram_ticks / SAMPLES,
            complete_ticks / SAMPLES,
            complete_forced_ticks / SAMPLES,
            gain,
            split_ticks / SAMPLES,
            ratio,
            compiled_ticks / SAMPLES);
}

int main(void)
{
    retro_modex_state_t state;
    FILE *log;
    int aligned_valid;
    int precise_valid;
    int vram_aligned_valid;
    int vram_precise_valid;
    int opaque_vram_valid;
    int opaque_ram_valid;
    int color0_ram_valid = 0;
    int order_valid;
    int capacity_valid;
    int compiled_valid;

    build_sparse_sprite();
    build_opaque_test_sprite();
    if (retro_modex_init_ex(200, SCREEN_STRIDE, &state) != RETRO_MODEX_OK) {
        return 1;
    }

    aligned_valid = validate_background_width(4);
    precise_valid = validate_background_width(5);
    vram_aligned_valid = validate_vram_background_width(4);
    vram_precise_valid = validate_vram_background_width(5);
    opaque_vram_valid = validate_opaque_vram_draw();
    retro_sprite_linear_to_plane_major(
        (uint8_t __far *)g_opaque_sprite, 256);
    opaque_ram_valid = validate_opaque_ram_draw(&color0_ram_valid);
    order_valid = validate_add_order();
    capacity_valid = validate_capacity_limit();
    compiled_valid = validate_compiled();

    log = fopen("BATCH.LOG", "w");
    if (!log) {
        retro_modex_shutdown();
        return 2;
    }

    fprintf(log, "Mode X RAM Sprite Batch Benchmark\n");
    fprintf(log, "PIT ticks smart-width/forced-5-byte, %u samples\n\n",
            SAMPLES);
    fprintf(log, "RAM transfer validation: aligned=%s precise=%s\n",
        aligned_valid ? "PASS" : "FAIL",
        precise_valid ? "PASS" : "FAIL");
    fprintf(log, "VRAM transfer validation: aligned=%s precise=%s\n\n",
        vram_aligned_valid ? "PASS" : "FAIL",
        vram_precise_valid ? "PASS" : "FAIL");
    fprintf(log, "Opaque draw validation: VRAM=%s RAM=%s mixed-COLOR0=%s\n\n",
        opaque_vram_valid ? "PASS" : "FAIL",
        opaque_ram_valid ? "PASS" : "FAIL",
        color0_ram_valid ? "PASS" : "FAIL");
    fprintf(log, "Batch validation: add-order=%s capacity=%s compiled=%s\n\n",
        order_valid ? "PASS" : "FAIL",
        capacity_valid ? "PASS" : "FAIL",
        compiled_valid ? "PASS" : "FAIL");
    if (!aligned_valid || !precise_valid ||
        !vram_aligned_valid || !vram_precise_valid) {
        fclose(log);
        retro_modex_shutdown();
        return 3;
    }
    if (!opaque_vram_valid || !opaque_ram_valid || !color0_ram_valid ||
        !order_valid || !capacity_valid || !compiled_valid) {
        fclose(log);
        retro_modex_shutdown();
        return 4;
    }
    retro_sprite_linear_to_plane_major(g_sprite, 256);
    retro_compile_sprite(g_compiled, sizeof(g_compiled), g_sprite, 16, 16,
                         SCREEN_STRIDE);
    set_timer_mode(PIT_MODE_2);
    report_case(log, 4, 0);
    report_case(log, 4, 1);
    report_case(log, 16, 0);
    report_case(log, 16, 1);
    set_timer_mode(PIT_MODE_3);

    fclose(log);
    retro_modex_shutdown();
    return 0;
}
