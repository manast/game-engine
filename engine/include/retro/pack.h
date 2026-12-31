/**
 * @file pack.h
 * @brief Compressed assets that unpack straight to where they are used
 *
 * A pack is one block of data, written by tools/pack_assets.py: a directory,
 * then the entries one after the other. It may be a file of its own or the
 * last part of any file, such as the program itself.
 *
 * Entries are deflate streams. The unpacker is 386 code. It uses the output as
 * its window, so unpacking takes no memory except for a work buffer that can
 * be anything that is free while loading, and reads the file in pieces as
 * large as that buffer allows. Entries that follow each other in the file are
 * read without going back, so put them in the order in which they are loaded:
 * on a diskette every extra seek and every extra read costs up to 0.2 s.
 *
 *   static retro_pack_entry_t __far entries[COUNT];
 *   retro_pack_t pack;
 *   retro_pack_open(&pack, "GAME.EXE", entries, COUNT);
 *   retro_pack_begin(&pack, work, 24000);      work starts on a paragraph
 *   retro_pack_load(&pack, SKY, sky);
 *   retro_pack_load(&pack, SPRITES, sheet);
 *   retro_pack_close(&pack);
 *
 * Music interrupts may go on during all of this. While the disk is read, DOS
 * errors (no disk, bad sector) make the load fail; DOS prints nothing.
 */

#ifndef RETRO_PACK_H
#define RETRO_PACK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Of the work buffer, the part that the unpacker needs for itself. */
#define RETRO_PACK_TABLES   5200U
#define RETRO_PACK_MIN_WORK (RETRO_PACK_TABLES + 512U)
/** With this much, each read takes one cylinder of a 1.44 MB diskette, provided
 *  that the file is the first one on it. The next track passes by while the
 *  heads step, so that is when unpacking costs no time. */
#define RETRO_PACK_CYLINDER 18432U
#define RETRO_PACK_GOOD_WORK (RETRO_PACK_TABLES + RETRO_PACK_CYLINDER)

typedef struct {
    uint32_t offset;                /**< From the start of the pack, even */
    uint16_t packed;                /**< Bytes in the file */
    uint16_t size;                  /**< Bytes when unpacked */
    uint16_t pitch;                 /**< Not 0: each byte is stored as the
                                         difference to the one this far back */
} retro_pack_entry_t;

/* unpack.asm knows this layout. */
typedef struct {
    int file;
    uint16_t work;                  /**< Segment: tables, then file data */
    uint16_t end;                   /**< End of the work buffer */
    uint16_t next;                  /**< Next byte in it to unpack */
    uint16_t limit;                 /**< End of the file data in it */
    uint32_t position;              /**< In the file, of that end */
    uint16_t first_read;            /**< Bytes to read next, and */
    uint16_t read;                  /**< each time after that */
    uint32_t base;                  /**< Of the pack in the file */
    const retro_pack_entry_t __far *entries;
    uint16_t count;
} retro_pack_t;

/** Read the directory. Returns 0 when the file has no pack at its end, or one
 *  with more than `capacity` entries. */
int retro_pack_open(retro_pack_t *pack, const char *path,
                    retro_pack_entry_t __far *entries, uint16_t capacity);

/** Lend a work buffer, up to 65520 bytes from the start of a paragraph. Call it
 *  again whenever the buffer has been used for something else. */
void retro_pack_begin(retro_pack_t *pack, void __far *work, uint16_t bytes);

/** Unpack an entry. It must not run past the end of the segment. Returns its
 *  size, or 0 when it cannot be read. */
uint16_t retro_pack_load(retro_pack_t *pack, uint16_t entry, void __far *dest);

void retro_pack_close(retro_pack_t *pack);

/**
 * Pictures pack about a quarter smaller when neighboring pixels are next to each
 * other. This turns rows of pixels, in place, into what Mode X wants: per row
 * plane 0, 1, 2 and 3. The width is a multiple of 4, at most 512.
 */
void retro_planar_rows(uint8_t __far *pixels, uint16_t width, uint16_t rows);

/* unpack.asm */
uint16_t retro_unpack(retro_pack_t *pack, uint8_t __far *dest);
void retro_undo_delta(uint8_t __far *data, uint16_t size, uint16_t pitch);
void __interrupt __far retro_disk_error(void);

#ifdef __WATCOMC__
#pragma aux retro_unpack parm caller [] value [ax] modify [ax bx cx dx si di es]
#pragma aux retro_undo_delta parm caller [] modify [ax bx cx dx si di es]
#pragma aux retro_planar_rows parm caller [] modify [ax bx cx dx si di es]
#endif

#ifdef __cplusplus
}
#endif

#endif /* RETRO_PACK_H */
