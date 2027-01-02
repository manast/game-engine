/**
 * @file ring_strips.h
 * Compile a strip source for retro_ring_init_stream(). Pair each instance
 * with RETRO_RING_STRIPS in ring_strips.inc. No runtime layout interpreter.
 *
 * A chunk has 'columns' addresses per plane. 'map' selects a chunk for
 * each place. The chunk has 'ram_count' planar row pointers in 'rows' and
 * four offsets per column in 'strips'. Offsets are relative to the original
 * cache base in VGA address units. Each strip covers 'step' master rows.
 */
#ifndef RETRO_RING_STRIPS_H
#define RETRO_RING_STRIPS_H

#include <retro/ring_scroll.h>

/* Stringify after substituting the Watcom symbol. */
#define RETRO_STRIP_PRAGMA_(x) _Pragma(#x)
#define RETRO_STRIP_PRAGMA(x) RETRO_STRIP_PRAGMA_(x)

#define RETRO_RING_DEFINE_STRIPS(name, columns, ram_count, step, map, rows, strips) \
    enum { name##_step = (step) }; \
    static uint16_t name##_base, name##_moved, name##_span, name##_next; \
    void name##_upload(const uint8_t __far * __far *, uint16_t, uint16_t, \
                       uint16_t, uint16_t); \
    void name##_move(uint16_t, uint16_t); \
    RETRO_STRIP_PRAGMA(aux name##_upload parm caller [] modify [ax bx cx dx si di es]) \
    RETRO_STRIP_PRAGMA(aux name##_move parm caller [] modify [ax dx]) \
    static void name##_stream(uint16_t source, uint16_t dest, uint16_t phase, \
                              uint16_t count) \
    { \
        uint16_t chunk = (map)[source / (columns)]; \
        uint16_t col = source % (columns); \
        const uint16_t __far *strip = (strips) + chunk * (4 * (columns)) + col * 4 + phase; \
        const uint8_t __far * __far *ram = (rows); \
        if (ram_count) ram += chunk * (ram_count); \
        do { \
            uint16_t offset = *strip++; \
            if (offset < name##_moved) offset += name##_span; \
            name##_upload(ram, col + phase * (columns), dest, phase, \
                          name##_base + offset); \
            phase++; \
        } while (--count); \
    }

/* After loading the cache and before initializing the ring. The span is
 * nonzero, a multiple of step, and excludes the extra rolling strip. */
#define RETRO_RING_STRIPS_RESET(name, base, span) do { \
    name##_span = (span); \
    name##_base = (base); \
    name##_moved = 0; \
    name##_next = 4 * name##_step; \
} while (0)

/* Copy the leading strip to the end. Until a full turn is complete, the
 * uploader adjusts just those offsets that have already moved. */
#define RETRO_RING_STRIPS_ROLL(name) do { \
    uint16_t from = name##_base + name##_moved; \
    name##_move(from, from + name##_span); \
    name##_next += 4 * name##_step; \
    name##_moved += name##_step; \
    if (name##_moved == name##_span) { \
        name##_base += name##_span; \
        name##_moved = 0; \
    } \
} while (0)

/* Immediately before retro_ring_scroll. Coordinates start at zero and
 * advance monotonically within the ring's limit. Low 16 bits suffice. */
#define RETRO_RING_STRIPS_ADVANCE(name, scroll_x) do { \
    uint16_t name##_target = (uint16_t)(scroll_x); \
    while ((int16_t)(name##_target - name##_next) >= 0) RETRO_RING_STRIPS_ROLL(name); \
} while (0)

/* For a game that advances at most one pixel per frame, a single equality
 * check suffices, including when the low word wraps. */
#define RETRO_RING_STRIPS_STEP(name, scroll_x) do { \
    if ((uint16_t)(scroll_x) == name##_next) RETRO_RING_STRIPS_ROLL(name); \
} while (0)

#endif
