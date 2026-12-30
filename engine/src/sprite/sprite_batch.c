/**
 * @file sprite_batch.c
 * @brief Batch sprite renderer implementation - minimizes VGA register switches
 *
 * This module executes sprite operations in transfer-specific phases:
 * 1. VRAM background restores/saves use Write Mode 1 latch copies.
 * 2. Far-RAM fallback backgrounds use plane-batched transfers.
 * 3. Sprite pixels may remain in RAM; draws are batched per destination plane.
 *
 * The per-plane draw approach reduces Map Mask switches from N×4 to just 4,
 * where N is the number of sprites. For 10 sprites, that's 40→4 = 10× fewer!
 */

#include <retro/sprite_batch.h>
#include <retro/compiled_sprite.h>
#include <retro/modex_blit.h>
#include <retro/modex_sprite_blit.h>
#include <string.h>

/*============================================================================
 * TEMPORARY DESCRIPTOR ARRAYS
 *
 * These hold the packed descriptors for the ASM batch routines.
 * We build them from the full sprite_batch_entry_t array, filtering by flags.
 *============================================================================*/
#define MAX_BATCH_DESC RETRO_SPRITE_BATCH_MAX

/* Static descriptor buffers - avoid malloc in DOS */
static retro_batch_draw_desc_t g_draw_descs[MAX_BATCH_DESC];
static retro_batch_draw_opaque_desc_t g_opaque_draw_descs[MAX_BATCH_DESC];
static retro_batch_bg_desc_t g_restore_descs[MAX_BATCH_DESC];
static retro_batch_bg_desc_t g_save_descs[MAX_BATCH_DESC];

/* COLOR0 precise uses separate bg descriptor arrays (5 bytes/row scratch) */
static retro_batch_bg_desc_t g_precise_restore_descs[MAX_BATCH_DESC];
static retro_batch_bg_desc_t g_precise_save_descs[MAX_BATCH_DESC];
static retro_batch_bg_ram_desc_t g_ram_restore_descs[MAX_BATCH_DESC];
static retro_batch_bg_ram_desc_t g_ram_save_descs[MAX_BATCH_DESC];

/* The RAM and VRAM background lists are phase-local and never live together. */
#define RAM_VRAM_RESTORE_DESCS \
    ((retro_batch_bg_vram_desc_t *)g_ram_restore_descs)
#define RAM_VRAM_SAVE_DESCS \
    ((retro_batch_bg_vram_desc_t *)g_ram_save_descs)

/*============================================================================
 * API: Initialize batch
 *============================================================================*/
void retro_sprite_batch_init(retro_sprite_batch_t *batch,
                              retro_sprite_batch_entry_t *buffer,
                              uint16_t capacity,
                              uint16_t stride,
                              uint16_t scratch_stride)
{
    batch->entries = buffer;
    batch->count = 0;
    batch->capacity = capacity < MAX_BATCH_DESC ? capacity : MAX_BATCH_DESC;
    batch->stride = stride;
    batch->scratch_stride = scratch_stride;

    /* RAM sprites disabled by default - call init_ram to enable */
    batch->ram_entries = NULL;
    batch->ram_count = 0;
    batch->ram_capacity = 0;
}

/*============================================================================
 * API: Clear batch for new frame
 *============================================================================*/
void retro_sprite_batch_clear(retro_sprite_batch_t *batch)
{
    batch->count = 0;
    batch->ram_count = 0;  /* Also clear RAM sprites */
}

/*============================================================================
 * API: Add sprite to batch
 *============================================================================*/
int retro_sprite_batch_add(retro_sprite_batch_t *batch,
                            uint16_t old_vram,
                            uint16_t new_vram,
                            uint16_t scratch,
                            uint16_t sprite_cache,
                            uint8_t flags)
{
    retro_sprite_batch_entry_t *entry;

    if (batch->count >= batch->capacity) {
        return 0;
    }

    entry = &batch->entries[batch->count++];
    entry->old_vram = old_vram;
    entry->new_vram = new_vram;
    entry->scratch = scratch;
    entry->sprite_cache = sprite_cache;
    entry->flags = flags;
    entry->sprite_type = SPRITE_TYPE_NORMAL;
    entry->x_offset = 0;

    return 1;
}

/*============================================================================
 * API: Add mirrored sprite to batch
 *============================================================================*/
int retro_sprite_batch_add_mirror(retro_sprite_batch_t *batch,
                                   uint16_t old_vram,
                                   uint16_t new_vram,
                                   uint16_t scratch,
                                   uint16_t sprite_cache,
                                   uint8_t flags)
{
    retro_sprite_batch_entry_t *entry;

    if (batch->count >= batch->capacity) {
        return 0;
    }

    entry = &batch->entries[batch->count++];
    entry->old_vram = old_vram;
    entry->new_vram = new_vram;
    entry->scratch = scratch;
    entry->sprite_cache = sprite_cache;
    entry->flags = flags;
    entry->sprite_type = SPRITE_TYPE_MIRROR;
    entry->x_offset = 0;

    return 1;
}

int retro_sprite_batch_add_opaque(retro_sprite_batch_t *batch,
                                   uint16_t old_vram,
                                   uint16_t new_vram,
                                   uint16_t scratch,
                                   uint16_t sprite_cache,
                                   uint8_t x_offset,
                                   uint8_t flags)
{
    retro_sprite_batch_entry_t *entry;

    if (batch->count >= batch->capacity) {
        return 0;
    }

    entry = &batch->entries[batch->count++];
    entry->old_vram = old_vram;
    entry->new_vram = new_vram;
    entry->scratch = scratch;
    entry->sprite_cache = sprite_cache;
    entry->flags = flags;
    entry->sprite_type = SPRITE_TYPE_OPAQUE;
    entry->x_offset = x_offset & 3;

    return 1;
}

/*============================================================================
 * API: Add COLOR0 sprite with arbitrary X offset (precise)
 *============================================================================*/
int retro_sprite_batch_add_color0_precise(retro_sprite_batch_t *batch,
                                           uint16_t old_vram,
                                           uint16_t new_vram,
                                           uint16_t scratch,
                                           uint16_t sprite_cache,
                                           uint8_t x_offset,
                                           uint8_t flags)
{
    retro_sprite_batch_entry_t *entry;

    if (batch->count >= batch->capacity) {
        return 0;
    }

    entry = &batch->entries[batch->count++];
    entry->old_vram = old_vram;
    entry->new_vram = new_vram;
    entry->scratch = scratch;
    entry->sprite_cache = sprite_cache;
    entry->flags = flags;
    entry->sprite_type = SPRITE_TYPE_COLOR0_PRECISE;
    entry->x_offset = x_offset & 3;

    return 1;
}

/*============================================================================
 * API: Initialize RAM sprite support
 *============================================================================*/
void retro_sprite_batch_init_ram(retro_sprite_batch_t *batch,
                                  retro_sprite_batch_entry_ram_t *ram_buffer,
                                  uint16_t ram_capacity)
{
    batch->ram_entries = ram_buffer;
    batch->ram_count = 0;
    batch->ram_capacity =
        ram_capacity < MAX_BATCH_DESC ? ram_capacity : MAX_BATCH_DESC;
}

/*============================================================================
 * API: Add RAM-based COLOR0 sprite to batch
 *============================================================================*/
int retro_sprite_batch_add_ram(retro_sprite_batch_t *batch,
                                uint16_t old_vram,
                                uint16_t new_vram,
                                uint8_t __far *background_ram,
                                uint8_t __far *sprite_ram,
                                uint8_t x_offset,
                                uint8_t flags)
{
    return retro_sprite_batch_add_ram_offsets(
        batch, old_vram, new_vram, background_ram, sprite_ram,
        x_offset, x_offset, flags);
}

int retro_sprite_batch_add_ram_offsets(retro_sprite_batch_t *batch,
                                        uint16_t old_vram,
                                        uint16_t new_vram,
                                        uint8_t __far *background_ram,
                                        uint8_t __far *sprite_ram,
                                        uint8_t old_x_offset,
                                        uint8_t x_offset,
                                        uint8_t flags)
{
    retro_sprite_batch_entry_ram_t *entry;

    /* Check if RAM sprites are enabled */
    if (!background_ram || !batch->ram_entries ||
        batch->ram_count >= batch->ram_capacity) {
        return 0;
    }

    entry = &batch->ram_entries[batch->ram_count++];
    entry->old_vram = old_vram;
    entry->new_vram = new_vram;
    entry->background_ram = background_ram;
    entry->sprite_ram = sprite_ram;
    entry->background_vram = 0;
    entry->flags = flags;
    entry->old_x_offset = old_x_offset & 3;
    entry->x_offset = x_offset & 3;
    entry->clip_top = 0;
    entry->clip_bottom = 0;

    return 1;
}

/*============================================================================
 * API: Add RAM-based COLOR0 sprite with vertical clipping
 *============================================================================*/
int retro_sprite_batch_add_ram_clipped(retro_sprite_batch_t *batch,
                                        uint16_t old_vram,
                                        uint16_t new_vram,
                                        uint8_t __far *background_ram,
                                        uint8_t __far *sprite_ram,
                                        uint8_t x_offset,
                                        uint8_t flags,
                                        uint8_t clip_top,
                                        uint8_t clip_bottom)
{
    return retro_sprite_batch_add_ram_clipped_offsets(
        batch, old_vram, new_vram, background_ram, sprite_ram,
        x_offset, x_offset, flags, clip_top, clip_bottom);
}

int retro_sprite_batch_add_ram_clipped_offsets(
    retro_sprite_batch_t *batch,
    uint16_t old_vram,
    uint16_t new_vram,
    uint8_t __far *background_ram,
    uint8_t __far *sprite_ram,
    uint8_t old_x_offset,
    uint8_t x_offset,
    uint8_t flags,
    uint8_t clip_top,
    uint8_t clip_bottom)
{
    retro_sprite_batch_entry_ram_t *entry;

    /* Check if RAM sprites are enabled */
    if (!background_ram || !batch->ram_entries ||
        batch->ram_count >= batch->ram_capacity) {
        return 0;
    }

    /* Validate clipping (must leave at least 1 row) */
    if (clip_top + clip_bottom >= 16) {
        return 0;  /* Nothing to draw */
    }

    entry = &batch->ram_entries[batch->ram_count++];
    entry->old_vram = old_vram;
    entry->new_vram = new_vram;
    entry->background_ram = background_ram;
    entry->sprite_ram = sprite_ram;
    entry->background_vram = 0;
    entry->flags = flags;
    entry->old_x_offset = old_x_offset & 3;
    entry->x_offset = x_offset & 3;
    entry->clip_top = clip_top;
    entry->clip_bottom = clip_bottom;

    return 1;
}

int retro_sprite_batch_add_ram_vram_bg_offsets(
    retro_sprite_batch_t *batch,
    uint16_t old_vram,
    uint16_t new_vram,
    uint16_t background_vram,
    uint8_t __far *sprite_ram,
    uint8_t old_x_offset,
    uint8_t x_offset,
    uint8_t flags)
{
    return retro_sprite_batch_add_ram_vram_bg_clipped_offsets(
        batch, old_vram, new_vram, background_vram, sprite_ram,
        old_x_offset, x_offset, flags, 0, 0);
}

int retro_sprite_batch_add_ram_vram_bg_clipped_offsets(
    retro_sprite_batch_t *batch,
    uint16_t old_vram,
    uint16_t new_vram,
    uint16_t background_vram,
    uint8_t __far *sprite_ram,
    uint8_t old_x_offset,
    uint8_t x_offset,
    uint8_t flags,
    uint8_t clip_top,
    uint8_t clip_bottom)
{
    retro_sprite_batch_entry_ram_t *entry;

    if (!batch->ram_entries || batch->ram_count >= batch->ram_capacity ||
        background_vram == 0xFFFFu || clip_top + clip_bottom >= 16) {
        return 0;
    }

    entry = &batch->ram_entries[batch->ram_count++];
    entry->old_vram = old_vram;
    entry->new_vram = new_vram;
    entry->background_ram = NULL;
    entry->sprite_ram = sprite_ram;
    entry->background_vram = background_vram;
    entry->flags = flags;
    entry->old_x_offset = old_x_offset & 3;
    entry->x_offset = x_offset & 3;
    entry->clip_top = clip_top;
    entry->clip_bottom = clip_bottom;
    return 1;
}

static uint16_t build_ram_bg_descriptors(
    retro_sprite_batch_t *batch,
    uint8_t operation,
    retro_batch_bg_ram_desc_t *descriptors)
{
    uint16_t i;
    uint16_t count = 0;

    for (i = 0; i < batch->ram_count && count < MAX_BATCH_DESC; i++) {
        retro_sprite_batch_entry_ram_t *entry = &batch->ram_entries[i];
        uint16_t rows;

        if (!entry->background_ram || !(entry->flags & operation)) {
            continue;
        }

        rows = 16 - entry->clip_top - entry->clip_bottom;
        if (rows == 0 || rows > 16) {
            continue;
        }

        descriptors[count].screen_vram =
            operation == BATCH_RESTORE ? entry->old_vram : entry->new_vram;
        descriptors[count].rows = rows;
        descriptors[count].scratch_ram = entry->background_ram;
        descriptors[count].row_bytes =
            (operation == BATCH_RESTORE
                ? entry->old_x_offset
                : entry->x_offset) == 0 ? 4 : 5;
        count++;
    }

    return count;
}

static uint16_t build_ram_bg_vram_descriptors(
    retro_sprite_batch_t *batch,
    uint8_t operation,
    retro_batch_bg_vram_desc_t *descriptors)
{
    uint16_t i;
    uint16_t count = 0;

    for (i = 0; i < batch->ram_count && count < MAX_BATCH_DESC; i++) {
        retro_sprite_batch_entry_ram_t *entry = &batch->ram_entries[i];
        uint16_t rows;

        if (entry->background_ram || !(entry->flags & operation)) {
            continue;
        }

        rows = 16 - entry->clip_top - entry->clip_bottom;
        if (rows == 0 || rows > 16) {
            continue;
        }

        descriptors[count].screen_vram =
            operation == BATCH_RESTORE ? entry->old_vram : entry->new_vram;
        descriptors[count].scratch_vram = entry->background_vram;
        descriptors[count].rows = rows;
        descriptors[count].row_bytes =
            (operation == BATCH_RESTORE
                ? entry->old_x_offset
                : entry->x_offset) == 0 ? 4 : 5;
        count++;
    }

    return count;
}

void retro_sprite_batch_execute_restore_ram(retro_sprite_batch_t *batch)
{
    uint16_t count = build_ram_bg_descriptors(
        batch, BATCH_RESTORE, g_ram_restore_descs);

    if (count > 0) {
        modex_batch_restore_bg_ram(
            (retro_batch_bg_ram_desc_t __far *)g_ram_restore_descs,
            count, batch->stride);
    }
}

void retro_sprite_batch_execute_save_ram(retro_sprite_batch_t *batch)
{
    uint16_t count = build_ram_bg_descriptors(
        batch, BATCH_SAVE, g_ram_save_descs);

    if (count > 0) {
        modex_batch_save_bg_ram(
            (retro_batch_bg_ram_desc_t __far *)g_ram_save_descs,
            count, batch->stride);
    }
}

/*============================================================================
 * API: Execute batch - OPTIMIZED per-plane processing
 *
 * Execution order:
 * 1. Build restore descriptor list → ASM batch restore (Write Mode 1)
 * 2. Build save descriptor list → ASM batch save (Write Mode 1)
 * 3. For each plane 0-3:
 *    - Build draw descriptor list → ASM batch draw for that plane
 *
 * For mirrored sprites, we fall back to individual blitter calls since
 * the mirror blitter has different logic.
 *============================================================================*/

/* Static descriptor buffers for RAM sprites */
static retro_batch_draw_ram_precise_desc_t g_ram_draw_descs[MAX_BATCH_DESC];

/* Consecutive RAM sprites drawn by the same routine. */
enum { RAM_RUN_COLOR0, RAM_RUN_OPAQUE, RAM_RUN_COMPILED };
typedef struct {
    uint8_t kind;
    uint8_t count;
} ram_draw_run_t;
static ram_draw_run_t g_ram_draw_runs[MAX_BATCH_DESC];

/*
 * Build RAM draw descriptors in add order. Consecutive sprites of the same
 * kind share a run, and drawing the runs in order keeps later sprites in
 * front of earlier ones when masked and opaque parts overlap.
 * Returns the number of runs.
 */
static uint16_t build_ram_draw_descriptors(retro_sprite_batch_t *batch,
                                           uint16_t *draw_count)
{
    uint16_t i;
    uint16_t rows;
    uint16_t count = 0;
    uint16_t run_count = 0;
    uint8_t kind;
    uint8_t run_kind = 0xFF;
    uint8_t __far *pixels;
    retro_sprite_batch_entry_ram_t *entry;
    retro_batch_draw_ram_precise_desc_t *descriptor;

    for (i = 0; i < batch->ram_count && count < MAX_BATCH_DESC; i++) {
        entry = &batch->ram_entries[i];
        if (!(entry->flags & BATCH_DRAW)) continue;

        rows = 16 - entry->clip_top - entry->clip_bottom;
        if (rows == 0 || rows > 16) continue;

        kind = (entry->flags & BATCH_OPAQUE) ? RAM_RUN_OPAQUE
                                             : RAM_RUN_COLOR0;
        pixels = entry->sprite_ram;
        if (entry->flags & BATCH_COMPILED) {
            if (rows == 16 && !RETRO_VRAM_WRAPS(entry->new_vram, 16,
                                                batch->stride)) {
                kind = RAM_RUN_COMPILED;
            } else {
                /* Compiled code always draws every row, and its wide writes
                 * may not straddle FFFFh. Draw the pixels it came from. */
                pixels = (uint8_t __far *)
                    ((retro_compiled_sprite_t __far *)pixels)->pixels;
                kind = RAM_RUN_COLOR0;
            }
        }
        if (kind != run_kind) {
            g_ram_draw_runs[run_count].kind = kind;
            g_ram_draw_runs[run_count++].count = 0;
            run_kind = kind;
        }
        g_ram_draw_runs[run_count - 1].count++;

        descriptor = &g_ram_draw_descs[count++];
        descriptor->dest_vram = entry->new_vram;
        descriptor->x_offset = entry->x_offset;
        descriptor->rows = rows == 16 ? 0 : (uint8_t)rows;
        descriptor->src_ram = pixels + (entry->clip_top * 16);
    }

    *draw_count = count;
    return run_count;
}

/* Draw every run for one plane. The caller has selected the plane. */
static void draw_ram_runs_one_plane(uint16_t run_count, uint16_t stride,
                                    uint8_t plane)
{
    uint16_t i;
    uint16_t count;
    retro_batch_draw_ram_precise_desc_t *descriptor = g_ram_draw_descs;

    for (i = 0; i < run_count; i++) {
        count = g_ram_draw_runs[i].count;
        if (g_ram_draw_runs[i].kind == RAM_RUN_COMPILED) {
            modex_batch_draw_compiled_one_plane(
                (retro_batch_draw_ram_precise_desc_t __far *)descriptor,
                count, plane);
        } else if (g_ram_draw_runs[i].kind == RAM_RUN_OPAQUE) {
            modex_batch_draw_opaque_ram_one_plane(
                (retro_batch_draw_ram_precise_desc_t __far *)descriptor,
                count, stride, 16, plane);
        } else {
            modex_batch_draw_ram_one_plane(
                (retro_batch_draw_ram_precise_desc_t __far *)descriptor,
                count, stride, 16, plane);
        }
        descriptor += count;
    }
}

void retro_sprite_batch_execute(retro_sprite_batch_t *batch)
{
    uint16_t i;
    uint16_t stride = batch->stride;
    uint16_t restore_count = 0;
    uint16_t save_count = 0;
    uint16_t draw_count = 0;
    uint16_t opaque_draw_count = 0;

    uint16_t color0_precise_count = 0;
    uint16_t precise_restore_count = 0;
    uint16_t precise_save_count = 0;
    uint16_t mirror_count = 0;
    uint16_t ram_draw_count = 0;
    uint16_t ram_run_count = 0;
    uint16_t ram_vram_restore_count;
    uint16_t ram_vram_save_count;

    if (batch->count == 0 && batch->ram_count == 0) {
        return;
    }

    /*------------------------------------------------------------------------
     * SINGLE PASS: Build all descriptor lists simultaneously (VRAM sprites)
     *------------------------------------------------------------------------*/
    for (i = 0; i < batch->count; i++) {
        retro_sprite_batch_entry_t *e = &batch->entries[i];
        uint8_t flags = e->flags;

        if (e->sprite_type == SPRITE_TYPE_COLOR0_PRECISE ||
            (e->sprite_type == SPRITE_TYPE_OPAQUE && e->x_offset != 0)) {
            /* COLOR0 precise uses separate descriptor arrays (5 bytes/row scratch) */
            if ((flags & BATCH_RESTORE) && precise_restore_count < MAX_BATCH_DESC) {
                g_precise_restore_descs[precise_restore_count].screen_vram = e->old_vram;
                g_precise_restore_descs[precise_restore_count].scratch_vram = e->scratch;
                precise_restore_count++;
            }

            if ((flags & BATCH_SAVE) && precise_save_count < MAX_BATCH_DESC) {
                g_precise_save_descs[precise_save_count].screen_vram = e->new_vram;
                g_precise_save_descs[precise_save_count].scratch_vram = e->scratch;
                precise_save_count++;
            }

            if (flags & BATCH_DRAW) {
                if (e->sprite_type == SPRITE_TYPE_COLOR0_PRECISE) {
                    color0_precise_count++;
                } else if (opaque_draw_count < MAX_BATCH_DESC) {
                    g_opaque_draw_descs[opaque_draw_count].dest_vram = e->new_vram;
                    g_opaque_draw_descs[opaque_draw_count].src_vram = e->sprite_cache;
                    g_opaque_draw_descs[opaque_draw_count].x_offset = e->x_offset;
                    opaque_draw_count++;
                }
            }
        } else {
            /* Normal, COLOR0 aligned, and mirrored sprites */
            if ((flags & BATCH_RESTORE) && restore_count < MAX_BATCH_DESC) {
                g_restore_descs[restore_count].screen_vram = e->old_vram;
                g_restore_descs[restore_count].scratch_vram = e->scratch;
                restore_count++;
            }

            if ((flags & BATCH_SAVE) && save_count < MAX_BATCH_DESC) {
                g_save_descs[save_count].screen_vram = e->new_vram;
                g_save_descs[save_count].scratch_vram = e->scratch;
                save_count++;
            }

            if (flags & BATCH_DRAW) {
                if (e->sprite_type == SPRITE_TYPE_NORMAL &&
                    draw_count < MAX_BATCH_DESC) {
                    g_draw_descs[draw_count].dest_vram = e->new_vram;
                    g_draw_descs[draw_count].src_vram = e->sprite_cache;
                    draw_count++;
                } else if (e->sprite_type == SPRITE_TYPE_OPAQUE &&
                           opaque_draw_count < MAX_BATCH_DESC) {
                    g_opaque_draw_descs[opaque_draw_count].dest_vram = e->new_vram;
                    g_opaque_draw_descs[opaque_draw_count].src_vram = e->sprite_cache;
                    g_opaque_draw_descs[opaque_draw_count].x_offset = e->x_offset;
                    opaque_draw_count++;
                } else if (e->sprite_type == SPRITE_TYPE_MIRROR) {
                    mirror_count++;
                }
            }
        }
    }

    /*------------------------------------------------------------------------
     * Build descriptor lists for RAM sprites
     * RAM sprites use precise bg save (5 bytes/row) since they support x_offset
     * Non-clipped sprites go into the unified draw array with rows=0 (fast path).
     * Clipped sprites are handled in Phase 2b (saves + draw descriptors).
     *------------------------------------------------------------------------*/
    ram_run_count = build_ram_draw_descriptors(batch, &ram_draw_count);

    /*------------------------------------------------------------------------
     * Pre-scan clipped RAM sprites: detect operations + build draw descriptors
     * before the WM1 session (pure C work, no VRAM access).
     *------------------------------------------------------------------------*/
    retro_sprite_batch_execute_restore_ram(batch);

    ram_vram_restore_count = build_ram_bg_vram_descriptors(
        batch, BATCH_RESTORE, RAM_VRAM_RESTORE_DESCS);
    ram_vram_save_count = build_ram_bg_vram_descriptors(
        batch, BATCH_SAVE, RAM_VRAM_SAVE_DESCS);

    {
        uint8_t need_wm1;

        /*====================================================================
         * UNIFIED WRITE MODE 1 SESSION
         *
         * All background restore/save operations in ONE WM1 session.
         * Previously: up to 4 separate WM1 sessions (8+ port writes)
         * Now: 1 session (3 port writes: set WM1 + set all planes + restore WM0)
         *====================================================================*/
        need_wm1 = (restore_count > 0 || save_count > 0 ||
                     precise_restore_count > 0 || precise_save_count > 0 ||
                     ram_vram_restore_count > 0 || ram_vram_save_count > 0);

        if (need_wm1) {
            modex_set_write_mode_1();

            /* Phase 1&2: Batch aligned bg restore+save (_no_mode: no WM1 setup) */
            if (restore_count > 0 || save_count > 0) {
                modex_batch_restore_save_bg_no_mode(
                    (retro_batch_bg_desc_t __far *)g_restore_descs, restore_count,
                    (retro_batch_bg_desc_t __far *)g_save_descs, save_count,
                    stride, batch->scratch_stride);
            }

            /* Phase 1&2 precise: Batch precise bg restore+save (_no_mode) */
            if (precise_restore_count > 0 || precise_save_count > 0) {
                modex_batch_restore_save_bg_latch5_no_mode(
                    (retro_batch_bg_desc_t __far *)g_precise_restore_descs, precise_restore_count,
                    (retro_batch_bg_desc_t __far *)g_precise_save_descs, precise_save_count,
                    stride);
            }

            if (ram_vram_restore_count > 0 || ram_vram_save_count > 0) {
                    modex_batch_restore_save_bg_vram_no_mode(
                        (retro_batch_bg_vram_desc_t __far *)RAM_VRAM_RESTORE_DESCS,
                        ram_vram_restore_count,
                        (retro_batch_bg_vram_desc_t __far *)RAM_VRAM_SAVE_DESCS,
                        ram_vram_save_count, stride);
                    }

            modex_restore_write_mode_0();
        }
    }

    retro_sprite_batch_execute_save_ram(batch);

    /*========================================================================
     * DRAW PHASE
     *
     * Phase 3a/3b: Masked + aligned color0 VRAM sprites use their own
     * internal plane management (kept for backward compatibility).
     *
     * Unified plane loop: color0_precise VRAM + RAM sprites share ONE
     * for(plane=0..3) loop.
     *
     * Previously: up to 3 separate 4-plane loops (~15 plane switches)
     * Now: 1 unified loop (4 plane switches + 1 restore = 5 port writes)
     *========================================================================*/

    /* Phase 3a: Masked VRAM sprites (own plane loop, Read Map = 0 internally) */
    if (draw_count > 0 || opaque_draw_count > 0) {
        modex_batch_draw_mixed_all_planes(
            (retro_batch_draw_desc_t __far *)g_draw_descs, draw_count,
            (retro_batch_draw_opaque_desc_t __far *)g_opaque_draw_descs,
            opaque_draw_count, stride, stride, stride);
    }

    /* Unified plane loop: color0_precise + RAM sprites share 4 plane switches */
    if (color0_precise_count > 0 || ram_draw_count > 0) {
        uint8_t plane;
        for (plane = 0; plane < 4; plane++) {
            modex_set_plane_read_write(plane);

            /* Color0 precise VRAM sprites (per-sprite, per-plane) */
            if (color0_precise_count > 0) {
                for (i = 0; i < batch->count; i++) {
                    retro_sprite_batch_entry_t *e = &batch->entries[i];
                    if (e->sprite_type == SPRITE_TYPE_COLOR0_PRECISE && (e->flags & BATCH_DRAW)) {
                        modex_sprite_blit_plane_color0_strided(
                            e->new_vram, e->sprite_cache,
                            stride, stride,
                            e->x_offset, plane);
                    }
                }
            }

            /* RAM sprites, in add order */
            draw_ram_runs_one_plane(ram_run_count, stride, plane);
        }
        modex_restore_all_planes();
    }

    /*------------------------------------------------------------------------
     * Phase 4: Individual draw for mirrored sprites (own plane management)
     *------------------------------------------------------------------------*/
    if (mirror_count > 0) {
        for (i = 0; i < batch->count; i++) {
            retro_sprite_batch_entry_t *e = &batch->entries[i];
            if ((e->flags & BATCH_DRAW) && e->sprite_type == SPRITE_TYPE_MIRROR) {
                modex_sprite_blit_aligned_mirror_strided(e->new_vram,
                                                          e->sprite_cache,
                                                          stride, stride);
            }
        }
    }
}

/*============================================================================
 * API: Split-phase batch execution
 *
 * For scrolling games with circular buffers, sprite background restore can
 * overwrite freshly-streamed tiles when the sprite crosses the buffer wrap
 * boundary. Split-phase execution solves this:
 *
 *   1. execute_restore()    → undo old sprites (may write stale tile data)
 *   2. stream_tiles()       → tile streaming fixes any stale data
 *   3. execute_save_draw()  → save fresh tiles + draw sprites
 *============================================================================*/

static void execute_restore_mode(retro_sprite_batch_t *batch,
                                 uint8_t manage_mode)
{
    uint16_t i;
    uint16_t stride = batch->stride;
    uint16_t restore_count = 0;
    uint16_t precise_restore_count = 0;
    uint16_t ram_vram_restore_count;
    uint8_t need_wm1;

    if (batch->count == 0 && batch->ram_count == 0) {
        return;
    }

    /* Build restore descriptor lists from VRAM sprites */
    for (i = 0; i < batch->count; i++) {
        retro_sprite_batch_entry_t *e = &batch->entries[i];
        if (!(e->flags & BATCH_RESTORE)) continue;

        if (e->sprite_type == SPRITE_TYPE_COLOR0_PRECISE ||
            (e->sprite_type == SPRITE_TYPE_OPAQUE && e->x_offset != 0)) {
            if (precise_restore_count < MAX_BATCH_DESC) {
                g_precise_restore_descs[precise_restore_count].screen_vram = e->old_vram;
                g_precise_restore_descs[precise_restore_count].scratch_vram = e->scratch;
                precise_restore_count++;
            }
        } else {
            if (restore_count < MAX_BATCH_DESC) {
                g_restore_descs[restore_count].screen_vram = e->old_vram;
                g_restore_descs[restore_count].scratch_vram = e->scratch;
                restore_count++;
            }
        }
    }

    ram_vram_restore_count = build_ram_bg_vram_descriptors(
        batch, BATCH_RESTORE, RAM_VRAM_RESTORE_DESCS);

    /* Execute restore-only WM1 session */
    need_wm1 = (restore_count > 0 || precise_restore_count > 0 ||
                ram_vram_restore_count > 0);

    if (need_wm1) {
        if (manage_mode) {
            modex_set_write_mode_1();
        }

        /* Batch aligned restores (pass 0 saves) */
        if (restore_count > 0) {
            modex_batch_restore_save_bg_no_mode(
                (retro_batch_bg_desc_t __far *)g_restore_descs, restore_count,
                (retro_batch_bg_desc_t __far *)g_save_descs, 0,
                stride, batch->scratch_stride);
        }

        /* Batch precise restores (pass 0 saves) */
        if (precise_restore_count > 0) {
            modex_batch_restore_save_bg_latch5_no_mode(
                (retro_batch_bg_desc_t __far *)g_precise_restore_descs, precise_restore_count,
                (retro_batch_bg_desc_t __far *)g_precise_save_descs, 0,
                stride);
        }

            if (ram_vram_restore_count > 0) {
                modex_batch_restore_save_bg_vram_no_mode(
                    (retro_batch_bg_vram_desc_t __far *)RAM_VRAM_RESTORE_DESCS,
                ram_vram_restore_count,
                    (retro_batch_bg_vram_desc_t __far *)RAM_VRAM_SAVE_DESCS,
                0, stride);
            }

        if (manage_mode) {
            modex_restore_write_mode_0();
        }
    }
}

void retro_sprite_batch_execute_restore(retro_sprite_batch_t *batch)
{
    retro_sprite_batch_execute_restore_ram(batch);
    execute_restore_mode(batch, 1);
}

void retro_sprite_batch_execute_restore_no_mode(retro_sprite_batch_t *batch)
{
    execute_restore_mode(batch, 0);
}

static void execute_save_draw_mode(retro_sprite_batch_t *batch,
                                   uint8_t manage_mode,
                                   uint8_t execute_save,
                                   uint8_t execute_draw)
{
    uint16_t i;
    uint16_t stride = batch->stride;
    uint16_t save_count = 0;
    uint16_t draw_count = 0;
    uint16_t opaque_draw_count = 0;
    uint16_t color0_precise_count = 0;
    uint16_t precise_save_count = 0;
    uint16_t mirror_count = 0;
    uint16_t ram_draw_count = 0;
    uint16_t ram_run_count = 0;
    uint16_t ram_vram_save_count = 0;
    uint8_t need_wm1;

    if (batch->count == 0 && batch->ram_count == 0) {
        return;
    }

    /* Build save + draw descriptor lists from VRAM sprites */
    for (i = 0; i < batch->count; i++) {
        retro_sprite_batch_entry_t *e = &batch->entries[i];
        uint8_t flags = e->flags;

        if (e->sprite_type == SPRITE_TYPE_COLOR0_PRECISE ||
            (e->sprite_type == SPRITE_TYPE_OPAQUE && e->x_offset != 0)) {
            if (execute_save && (flags & BATCH_SAVE) &&
                precise_save_count < MAX_BATCH_DESC) {
                g_precise_save_descs[precise_save_count].screen_vram = e->new_vram;
                g_precise_save_descs[precise_save_count].scratch_vram = e->scratch;
                precise_save_count++;
            }
            if (execute_draw && (flags & BATCH_DRAW)) {
                if (e->sprite_type == SPRITE_TYPE_COLOR0_PRECISE) {
                    color0_precise_count++;
                } else if (opaque_draw_count < MAX_BATCH_DESC) {
                    g_opaque_draw_descs[opaque_draw_count].dest_vram = e->new_vram;
                    g_opaque_draw_descs[opaque_draw_count].src_vram = e->sprite_cache;
                    g_opaque_draw_descs[opaque_draw_count].x_offset = e->x_offset;
                    opaque_draw_count++;
                }
            }
        } else {
            if (execute_save && (flags & BATCH_SAVE) &&
                save_count < MAX_BATCH_DESC) {
                g_save_descs[save_count].screen_vram = e->new_vram;
                g_save_descs[save_count].scratch_vram = e->scratch;
                save_count++;
            }
            if (execute_draw && (flags & BATCH_DRAW)) {
                if (e->sprite_type == SPRITE_TYPE_NORMAL &&
                    draw_count < MAX_BATCH_DESC) {
                    g_draw_descs[draw_count].dest_vram = e->new_vram;
                    g_draw_descs[draw_count].src_vram = e->sprite_cache;
                    draw_count++;
                } else if (e->sprite_type == SPRITE_TYPE_OPAQUE &&
                           opaque_draw_count < MAX_BATCH_DESC) {
                    g_opaque_draw_descs[opaque_draw_count].dest_vram = e->new_vram;
                    g_opaque_draw_descs[opaque_draw_count].src_vram = e->sprite_cache;
                    g_opaque_draw_descs[opaque_draw_count].x_offset = e->x_offset;
                    opaque_draw_count++;
                } else if (e->sprite_type == SPRITE_TYPE_MIRROR) {
                    mirror_count++;
                }
            }
        }
    }

    /* Build save + draw descriptors from non-clipped RAM sprites */
    if (execute_draw) {
        ram_run_count = build_ram_draw_descriptors(batch, &ram_draw_count);
    }

    if (execute_save) {
        ram_vram_save_count = build_ram_bg_vram_descriptors(
            batch, BATCH_SAVE, RAM_VRAM_SAVE_DESCS);
    }

    /* Save-only WM1 session */
    need_wm1 = (save_count > 0 || precise_save_count > 0 ||
                ram_vram_save_count > 0);

    if (execute_save && need_wm1) {
        if (manage_mode) {
            modex_set_write_mode_1();
        }

        /* Batch aligned saves (pass 0 restores) */
        if (save_count > 0) {
            modex_batch_restore_save_bg_no_mode(
                (retro_batch_bg_desc_t __far *)g_restore_descs, 0,
                (retro_batch_bg_desc_t __far *)g_save_descs, save_count,
                stride, batch->scratch_stride);
        }

        /* Batch precise saves (pass 0 restores) */
        if (precise_save_count > 0) {
            modex_batch_restore_save_bg_latch5_no_mode(
                (retro_batch_bg_desc_t __far *)g_precise_restore_descs, 0,
                (retro_batch_bg_desc_t __far *)g_precise_save_descs, precise_save_count,
                stride);
        }

            if (ram_vram_save_count > 0) {
                modex_batch_restore_save_bg_vram_no_mode(
                    (retro_batch_bg_vram_desc_t __far *)RAM_VRAM_RESTORE_DESCS,
                0,
                    (retro_batch_bg_vram_desc_t __far *)RAM_VRAM_SAVE_DESCS,
                ram_vram_save_count, stride);
            }

        if (manage_mode) {
            modex_restore_write_mode_0();
        }
    }

    if (manage_mode && execute_save) {
        retro_sprite_batch_execute_save_ram(batch);
    }

    /* DRAW PHASE - identical to retro_sprite_batch_execute() */

    /* Phase 3a: Masked VRAM sprites */
    if (execute_draw && (draw_count > 0 || opaque_draw_count > 0)) {
        modex_batch_draw_mixed_all_planes(
            (retro_batch_draw_desc_t __far *)g_draw_descs, draw_count,
            (retro_batch_draw_opaque_desc_t __far *)g_opaque_draw_descs,
            opaque_draw_count, stride, stride, stride);
    }

    if (execute_draw && ram_draw_count > 0 &&
        color0_precise_count == 0 && ram_run_count == 1 &&
        g_ram_draw_runs[0].kind == RAM_RUN_COLOR0) {
        modex_batch_draw_color0_ram_clipped_386(
            (retro_batch_draw_ram_precise_desc_t __far *)g_ram_draw_descs,
            ram_draw_count, stride, 16);
    } else if (execute_draw &&
               (color0_precise_count > 0 || ram_draw_count > 0)) {
        uint8_t plane;
        for (plane = 0; plane < 4; plane++) {
            modex_set_plane_read_write(plane);

            if (color0_precise_count > 0) {
                for (i = 0; i < batch->count; i++) {
                    retro_sprite_batch_entry_t *e = &batch->entries[i];
                    if (e->sprite_type == SPRITE_TYPE_COLOR0_PRECISE && (e->flags & BATCH_DRAW)) {
                        modex_sprite_blit_plane_color0_strided(
                            e->new_vram, e->sprite_cache,
                            stride, stride,
                            e->x_offset, plane);
                    }
                }
            }

            /* RAM sprites, in add order */
            draw_ram_runs_one_plane(ram_run_count, stride, plane);
        }
        modex_restore_all_planes();
    }

    /* Phase 4: Mirrored sprites */
    if (execute_draw && mirror_count > 0) {
        for (i = 0; i < batch->count; i++) {
            retro_sprite_batch_entry_t *e = &batch->entries[i];
            if ((e->flags & BATCH_DRAW) && e->sprite_type == SPRITE_TYPE_MIRROR) {
                modex_sprite_blit_aligned_mirror_strided(e->new_vram,
                                                          e->sprite_cache,
                                                          stride, stride);
            }
        }
    }
}

void retro_sprite_batch_execute_save_draw(retro_sprite_batch_t *batch)
{
    execute_save_draw_mode(batch, 1, 1, 1);
}

void retro_sprite_batch_execute_save_no_mode(retro_sprite_batch_t *batch)
{
    execute_save_draw_mode(batch, 0, 1, 0);
}

void retro_sprite_batch_execute_draw(retro_sprite_batch_t *batch)
{
    execute_save_draw_mode(batch, 0, 0, 1);
}
