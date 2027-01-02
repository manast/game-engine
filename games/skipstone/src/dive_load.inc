/* The 8x8 tiles replace the first reflection bank. The map occupies the
 * head of the idle lake, leaving the unpacker at the other end. */
#define LIFT_MAP_BYTES (((2U * LIFT_DROP + ROWS) / 8) * 2 * LIFT_COLUMNS)
#define LIFT_WORK ((LIFT_MAP_BYTES + 15U) & ~15U)
#if LAKE_BYTES < LIFT_WORK + RETRO_PACK_MIN_WORK
#error The lift map overlaps the unpacker
#endif

const uint8_t __far *load_dive(void)
{
    uint16_t entry = pack_stages[4].tiles + pack_stages[4].blocks;
    if (g_entries[entry].size > g_entries[pack_stages[4].first].size ||
        g_entries[entry+1].size != LIFT_MAP_BYTES) fail();
    sound_quiet();
    lend_lake(LIFT_WORK);
    if (!retro_pack_load(&g_pack, entry, g_skies[0]) ||
        !retro_pack_load(&g_pack, entry+1, g_lake)) fail();
    g_room = 0;
    return g_skies[0];
}
