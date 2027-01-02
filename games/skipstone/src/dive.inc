/* Both shafts share a full screen at the gallery doors. The scenery continues
 * behind the instruments. The thin energy line marks the bounce height. */
int16_t g_surface = 148;
static uint8_t g_dive, g_rising;
static const uint8_t __far *g_tiles;

static void dive_reset(void)
{
    g_dive = 0;
    g_surface = 148;
}

/* Eight glint inks animate the glass and gears. A bright crest followed
 * by a longer, darker wake reads as motion even at one update in eight. */
static void dive_shimmer(uint8_t *colors, uint8_t day)
{
    static const uint8_t shade[] = { 30, 26, 22, 18, 15, 13, 16, 22 };
    const uint8_t __far *ink = g_palettes + day * 768U;
    uint8_t i, phase = (g_time >> 3) & 7;

    for (i = 0; i < 8; i++) {
        uint16_t k = 3 * shade[(i + 8 - phase) & 7];
        *colors++ = ink[k];
        *colors++ = ink[k+1];
        *colors++ = ink[k+2];
    }
}

static uint16_t lift_top(void)
{
    uint16_t t = (uint16_t)(game_scene() - 5 * STAGE_SCENE);
    g_rising = t >= LIFT_ASCENT;
    if (g_rising) return LIFT_EXIT - t;
    return t - LIFT_START;
}

static void lift_row(uint16_t y, uint16_t dest)
{
    const uint16_t __far *map = (const uint16_t __far *)g_lake;
    if (g_rising && y < LIFT_DROP) y += LIFT_DROP + ROWS;
    modex_ring_upload_tiles8(map + (y >> 3) * LIFT_COLUMNS,
                             g_tiles + (y & 7) * 8, dest);
}

static void dive_enter(void)
{
    g_tiles = load_dive();
    g_palettes = g_scene->colors;
    g_dive = 1;
    g_surface = LIFT_RAIL;
    retro_ring_init_vertical(&g_ring, lift_top(), lift_row, ROWS,
                             ROWS, g_list, MAX_ITEMS);
}

static void draw_lift(void)
{
    uint16_t top = lift_top();
    uint16_t chain = top * 2 + 46;
    int16_t y = ROWS + 6 - (int16_t)(chain & 255);

    retro_ring_scroll_y(&g_ring, top, lift_row);
    /* A weight passes every 256 pixels, alternating sides. Both chains
     * stop and reverse with the camera. Leave half a sprite at each end
     * for clipping before the next weight comes into view. */
    if (y > -6 && y < ROWS + 6)
        put(SPR_LIFT_WEIGHT, (chain & 256) ? 310 : 18, y);
    put(SPR_LIFT_LEFT, 0, LIFT_RAIL);
    put(SPR_LIFT_RIGHT, 160, LIFT_RAIL);
}
