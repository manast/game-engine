/**
 * @file pack.c
 * @brief Directory and file handling of packs; unpack.asm does the work
 */

#include <retro/pack.h>
#include <dos.h>
#include <fcntl.h>
#include <i86.h>
#include <stdio.h>
#include <unistd.h>

#define MAGIC 0x4B435052UL          /* "RPCK" */

/* Boot sector, two FATs and the directory of a 1.44 MB diskette. */
#define DISK_START (33UL * 512)

/* The last bytes of the file. */
typedef struct {
    uint16_t count;
    uint16_t reserved;
    uint32_t bytes;                 /* of the pack, with this */
    uint32_t magic;
} tail_t;

static void (__interrupt __far *g_old_error)();

static void quiet_errors(void)
{
    g_old_error = _dos_getvect(0x24);
    _dos_setvect(0x24, retro_disk_error);
}

static void restore_errors(void)
{
    _dos_setvect(0x24, g_old_error);
}

static int read_directory(retro_pack_t *pack, retro_pack_entry_t __far *entries,
                          uint16_t capacity)
{
    tail_t tail;
    unsigned got, bytes;
    int32_t at = lseek(pack->file, -(int32_t)sizeof(tail), SEEK_END);

    if (at < 0 || _dos_read(pack->file, &tail, sizeof(tail), &got) ||
        got != sizeof(tail) || tail.magic != MAGIC || tail.count > capacity) {
        return 0;
    }
    pack->base = at + sizeof(tail) - tail.bytes;
    pack->entries = entries;
    pack->count = tail.count;
    bytes = tail.count * sizeof(*entries);
    return lseek(pack->file, pack->base, SEEK_SET) >= 0 &&
           !_dos_read(pack->file, entries, bytes, &got) && got == bytes;
}

int retro_pack_open(retro_pack_t *pack, const char *path,
                    retro_pack_entry_t __far *entries, uint16_t capacity)
{
    int ok = 0;

    pack->work = 0;
    quiet_errors();
    if (!_dos_open(path, O_RDONLY, &pack->file)) {
        ok = read_directory(pack, entries, capacity);
        if (!ok) _dos_close(pack->file);
    }
    restore_errors();
    return ok;
}

void retro_pack_begin(retro_pack_t *pack, void __far *work, uint16_t bytes)
{
    pack->work = 0;
    if (bytes < RETRO_PACK_MIN_WORK || FP_OFF(work) & 15) return;
    pack->work = FP_SEG(work) + (FP_OFF(work) >> 4);
    pack->end = bytes & ~1U;
    pack->next = pack->limit = RETRO_PACK_TABLES;
    pack->position = 0xFFFFFFFFUL;
    pack->read = pack->end - RETRO_PACK_TABLES;
    if (pack->read > RETRO_PACK_CYLINDER) pack->read = RETRO_PACK_CYLINDER;
}

uint16_t retro_pack_load(retro_pack_t *pack, uint16_t number, void __far *dest)
{
    const retro_pack_entry_t __far *entry = pack->entries + number;
    uint32_t at, ahead;
    uint16_t size = 0;

    if (!pack->work || number >= pack->count) return 0;
    at = pack->base + entry->offset;
    ahead = pack->position - at;
    quiet_errors();
    if (pack->position >= at && ahead <= pack->limit - RETRO_PACK_TABLES) {
        pack->next = pack->limit - (uint16_t)ahead;     /* it is in memory */
    } else {
        pack->next = pack->limit = RETRO_PACK_TABLES;
        pack->position = at;
        if (lseek(pack->file, at, SEEK_SET) < 0) pack->position = 0xFFFFFFFFUL;
    }
    if (pack->position != 0xFFFFFFFFUL) {
        pack->first_read = pack->read;
        if (pack->read == RETRO_PACK_CYLINDER) {
            pack->first_read -= (uint16_t)((pack->position + DISK_START) %
                                           RETRO_PACK_CYLINDER);
        }
        size = retro_unpack(pack, (uint8_t __far *)dest);
        if (size != entry->size) {
            size = 0;                               /* read it all again */
            pack->position = 0xFFFFFFFFUL;
        }
    }
    restore_errors();
    if (size && entry->pitch) {
        retro_undo_delta((uint8_t __far *)dest, size, entry->pitch);
    }
    return size;
}

void retro_pack_close(retro_pack_t *pack)
{
    if (pack->count) _dos_close(pack->file);
    pack->count = 0;
}
