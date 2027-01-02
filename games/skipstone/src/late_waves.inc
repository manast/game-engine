/* Each passage has its own rhythm. Leave enough distance before a boss for
 * the slowest survivors to exit, even with an unarmed pilot. The clock stops
 * over both boss fights and the change of scenery. */
static const wave_t bell_waves[] = {
    /* The Intake. Show an armoured shell, then interrupt the easy bank. */
    {  160, K_SHELLFISH, 1,  1, 114 }, {  400, K_BAT,       3, 35,  51 },
    {  550, K_SHELLFISH, 1,  1, 107 }, {  760, K_FISH,      2, 66,  79 },
    {  950, K_BAT,       4, 25, 100 }, { 1090, K_SHELLFISH, 1,  1,  64 },
    { 1210, K_FISH,      2, 60,  51 }, { 1420, K_BAT,       4, 25,  42 },
    { 1510, K_SHELLFISH, 1,  1, 116 }, { 1720, K_SHELLFISH, 2, 88,  76 },
    { 1880, K_BAT,       3, 28, 121 }, { 2030, K_FISH,      3, 58,  74 },
    { 2220, K_BAT,       2, 32,  38 }, { 2350, K_FISH,      2, 69,  94 },
    { 2490, K_SHELLFISH, 2, 70, 104 }, { 2580, K_BAT,       4, 26,  49 },
    { 2840, K_BAT,       4, 21, 100 }, { 3000, K_SHELLFISH, 1,  1,  42 },
    { 3110, K_FISH,      3, 56,  87 }, { 3310, K_BAT,       4, 25,  64 },
    { 3440, K_SHELLFISH, 2, 78, 111 }, { 3600, K_FISH,      2, 50,  51 },
    { 3740, K_BAT,       3, 24, 114 }, { 3860, K_BAT,       3, 24,  52 },
    { 4030, K_SHELLFISH, 2, 83,  74 }, { 4160, K_FISH,      3, 52,  66 },
    { 4310, K_BAT,       4, 29,  58 }, { 4760, K_CANTOR,    1,  1,  90 },

    /* Ride down between the pipes. Bats and fish cross the lift from
     * opposite ends. Clear the deck before entering the Bell chamber. */
    { 4980, K_BAT,       3, 35, 122 }, { 5140, K_FISH,      2, 52,  68 },
    { 5280, K_SHELLFISH, 1,  1,  52 }, { 5420, K_BAT,       3, 25,  45 },
    { 5600, K_SHELLFISH, 2, 73,  68 }, { 5800, K_FISH,      2, 62,  86 },
    /* The flooded gallery. Fish leap between high and low flocks.
     * Keep each fish in its own water or rail movement pattern. */
    { LIFT_GALLERY +  55, K_BAT,       3, 26,  48 },
    { LIFT_GALLERY + 152, K_FISH,      2, 54,  87 },
    { LIFT_GALLERY + 290, K_SHELLFISH, 1,  1, 107 },
    { LIFT_GALLERY + 416, K_BAT,       4, 24,  68 },
    { LIFT_GALLERY + 574, K_FISH,      3, 55,  49 },
    { LIFT_GALLERY + 745, K_SHELLFISH, 1,  1,  55 },
    { LIFT_GALLERY + 874, K_BAT,       3, 26, 112 },
    { LIFT_GALLERY + 990, K_FISH,      1,  1,  61 },

    /* Ascent. Fish now dive from overhead. Leave a clear threshold. */
    { LIFT_ASCENT +  92, K_FISH,      2, 70,  57 },
    { LIFT_ASCENT + 241, K_SHELLFISH, 1,  1,  44 },
    { LIFT_ASCENT + 354, K_BAT,       4, 25, 105 },
    { LIFT_ASCENT + 520, K_FISH,      2, 53,  94 },
    { LIFT_ASCENT + 659, K_SHELLFISH, 1,  1, 103 },
    { LIFT_ASCENT + 820, K_FISH,      2, 63,  52 },
    { LIFT_ASCENT + 995, K_BAT,       4, 25,  68 },

    /* One last bank shot under the rose window before the toll. */
    { LIFT_EXIT +  76, K_SHELLFISH, 1,  1,  49 },
    { LIFT_EXIT + 192, K_FISH,      2, 51,  82 },
    { BELL_WARNING,    K_BELL,      1,  1,  69 }
};

static const wave_t hive_waves[] = {
    /* The Long Afternoon. The first needle always opens the first seal.
     * Each subsequent stinger locks on the pilot instead. */
    {  130, K_COURIER, 1,  1,  86 }, {  184, K_HORNET, 1,  1,  86 },
    {  480, K_PORTER,  3, 40, 115 }, {  660, K_COURIER,1,  1,  55 },
    {  714, K_HORNET,  1,  1,  67 }, {  990, K_PORTER, 4, 29,  58 },
    { 1160, K_HORNET,  2, 64, 105 }, { 1370, K_PORTER, 3, 31, 119 },
    { 1600, K_COURIER, 1,  1, 121 }, { 1654, K_HORNET, 1,  1,  95 },
    { 1830, K_PORTER,  2, 36,  57 }, { 2010, K_HORNET, 1,  1,  46 },
    { 2160, K_PORTER,  4, 25,  76 }, { 2400, K_COURIER,1,  1,  74 },
    { 2454, K_HORNET,  1,  1,  40 }, { 2640, K_PORTER, 3, 35, 116 },
    { 2810, K_HORNET,  2, 70,  83 }, { 3010, K_PORTER, 4, 29,  44 },
    { 3240, K_PORTER,  3, 31, 101 }, { 3390, K_COURIER,1,  1,  52 },
    { 3444, K_HORNET,  1,  1,  90 }, { 3630, K_PORTER, 3, 32, 107 },
    { 3820, K_HORNET,  1,  1, 128 }, { 3970, K_PORTER, 3, 28,  49 },
    { 4180, K_COURIER, 1,  1,  99 }, { 4234, K_HORNET, 1,  1,  79 },
    { 4490, K_PORTER,  4, 31,  67 }, { 5040, K_PRESS,  1,  1, 108 },

    /* The Royal Cells. A late porter slips a skimmer under a single
     * charging hornet. Paired hornets have that lane to themselves. */
    { 5220, K_PORTER,  4, 27,  59 }, { 5430, K_COURIER,1,  1, 101 },
    { 5484, K_HORNET,  1,  1, 106 }, { 5590, K_PORTER, 1,  1, 121 },
    { 5820, K_HORNET,  2, 60,  55 }, { 6100, K_PORTER, 4, 26,  97 },
    { 6340, K_COURIER, 1,  1,  53 }, { 6394, K_HORNET, 1,  1,  83 },
    { 6470, K_PORTER,  1,  1, 119 }, { 6710, K_PORTER, 4, 27,  56 },
    { 6890, K_HORNET,  2, 65,  94 }, { 7160, K_PORTER, 4, 27,  71 },
    { 7350, K_COURIER, 1,  1, 121 }, { 7404, K_HORNET, 1,  1,  99 },
    { 7530, K_PORTER,  1,  1, 114 }, { 7690, K_PORTER, 4, 21,  42 },
    { 7870, K_HORNET,  1,  1,  57 }, { 8010, K_PORTER, 3, 25, 122 },
    { 8220, K_COURIER, 1,  1,  73 }, { 8274, K_HORNET, 1,  1,  64 },
    { 8420, K_PORTER,  2, 31, 116 }, { 8660, K_HORNET, 2, 58, 102 },
    { 8900, K_PORTER,  4, 24,  62 }, { 9520, K_QUEEN,  1,  1,  83 }
};

static const wave_t express_waves[] = {
    /* The Salt Line. Three coupling chances, with room to drop low and
     * a new screen of buntings to cross each time. */
    {  180, K_CAR,     1,  1, 119 }, {  520, K_BUNTING, 4, 27,  45 },
    {  730, K_SIGNAL,  1,  1,  69 }, {  870, K_BUNTING, 3, 26, 105 },
    { 1070, K_BUNTING, 4, 31,  56 }, { 1240, K_SIGNAL,  1,  1, 119 },
    { 1420, K_SIGNAL,  1,  1,  53 }, { 1500, K_BUNTING, 2, 25, 117 },
    { 1730, K_CAR,     1,  1, 119 }, { 1810, K_BUNTING, 2, 28,  75 },
    { 2020, K_SIGNAL,  1,  1,  44 }, { 2150, K_BUNTING, 4, 27, 117 },
    { 2350, K_SIGNAL,  2, 90,  91 }, { 2540, K_BUNTING, 3, 23,  53 },
    { 2780, K_BUNTING, 4, 26, 114 }, { 2910, K_SIGNAL,  1,  1,  59 },
    { 3140, K_SIGNAL,  1,  1, 120 }, { 3220, K_BUNTING, 3, 28,  44 },
    { 3400, K_BUNTING, 4, 26, 103 }, { 3590, K_CAR,     1,  1, 119 },
    { 3630, K_BUNTING, 2, 33,  50 }, { 3920, K_SIGNAL,  1,  1,  67 },
    { 4000, K_BUNTING, 3, 26, 115 }, { 4190, K_SIGNAL,  1,  1, 112 },
    { 4340, K_BUNTING, 4, 23,  57 }, { 4900, K_COUPLER, 1,  1, 110 },

    /* The Broken Viaduct. Switch between crossing the bird formations
     * and reading the signal pair. */
    { 5070, K_BUNTING, 4, 26,  43 }, { 5230, K_SIGNAL,  1,  1, 114 },
    { 5350, K_BUNTING, 3, 25,  65 }, { 5540, K_SIGNAL,  1,  1,  44 },
    { 5620, K_BUNTING, 2, 26, 119 }, { 5830, K_SIGNAL,  2, 96,  86 },
    { 6020, K_BUNTING, 4, 26,  65 }, { 6270, K_SIGNAL,  1,  1, 117 },
    { 6350, K_BUNTING, 3, 29,  42 }, { 6530, K_BUNTING, 3, 25, 118 },
    { 6700, K_SIGNAL,  2, 68,  63 }, { 6910, K_BUNTING, 4, 28, 107 },
    { 7100, K_SIGNAL,  1,  1,  50 }, { 7220, K_BUNTING, 3, 27, 121 },
    { 7450, K_SIGNAL,  2, 68,  98 }, { 7660, K_BUNTING, 3, 24,  47 },
    { 7890, K_BUNTING, 3, 25, 107 }, { 8030, K_SIGNAL,  1,  1,  53 },
    { 8220, K_SIGNAL,  2, 76,  92 }, { 8420, K_BUNTING, 3, 27, 117 },
    { 8580, K_BUNTING, 4, 23,  49 }, { 8770, K_SIGNAL,  1,  1, 121 },
    { 8880, K_BUNTING, 3, 27,  59 }, { 9520, K_ENGINE,  1,  1, 114 }
};

static const wave_t light_waves[] = {
    /* The False Harbour. A single tender records your height. Later,
     * the second one latches the opposite lane. */
    {  150, K_TENDER, 1,  1,  80 }, {  410, K_ECHO,   3, 30,  42 },
    {  600, K_TENDER, 2, 38,  68 }, {  880, K_KEEPER, 1,  1, 128 },
    { 1020, K_ECHO,   4, 25, 109 }, { 1270, K_TENDER, 1,  1,  54 },
    { 1360, K_ECHO,   2, 39, 114 }, { 1600, K_KEEPER, 2, 90, 128 },
    { 1760, K_ECHO,   3, 24,  38 }, { 1960, K_TENDER, 2, 32,  76 },
    { 2180, K_ECHO,   3, 28, 105 }, { 2340, K_KEEPER, 1,  1, 128 },
    { 2510, K_TENDER, 2, 41,  50 }, { 2720, K_ECHO,   3, 28, 117 },
    { 2880, K_KEEPER, 1,  1, 128 }, { 2980, K_ECHO,   3, 28,  56 },
    { 3200, K_TENDER, 2, 32,  57 }, { 3450, K_KEEPER, 1,  1, 128 },
    { 3580, K_TENDER, 1,  1,  46 }, { 3740, K_ECHO,   4, 24, 107 },
    { 3910, K_ECHO,   3, 29,  49 }, { 4120, K_TENDER, 2, 42,  95 },
    { 4350, K_KEEPER, 1,  1, 128 }, { 4900, K_PILOT,  1,  1,  92 },

    /* Black Noon. Reverse the order of the cues. A high pilot can
     * steer the rings apart and escape under the crossing shots. */
    { 5100, K_KEEPER, 1,  1, 128 }, { 5200, K_TENDER, 2, 30,  64 },
    { 5420, K_ECHO,   3, 28, 119 }, { 5580, K_TENDER, 1,  1,  49 },
    { 5650, K_KEEPER, 1,  1, 128 }, { 5840, K_ECHO,   4, 23,  61 },
    { 6050, K_KEEPER, 1,  1, 128 }, { 6130, K_TENDER, 2, 40,  56 },
    { 6360, K_ECHO,   3, 26, 118 }, { 6500, K_TENDER, 1,  1,  45 },
    { 6600, K_KEEPER, 1,  1, 128 }, { 6790, K_ECHO,   4, 24, 100 },
    { 6980, K_TENDER, 2, 28,  53 }, { 7120, K_KEEPER, 1,  1, 128 },
    { 7350, K_ECHO,   4, 21,  68 }, { 7500, K_TENDER, 1,  1, 104 },
    { 7600, K_ECHO,   3, 28,  47 }, { 7750, K_KEEPER, 1,  1, 128 },
    { 7830, K_TENDER, 2, 33,  63 }, { 8090, K_ECHO,   4, 24,  58 },
    { 8240, K_KEEPER, 1,  1, 128 }, { 8460, K_ECHO,   3, 28, 109 },
    { 8650, K_TENDER, 2, 34,  46 }, { 8750, K_KEEPER, 1,  1, 128 },
    { 9010, K_ECHO,   3, 26, 115 }, { 9520, K_WARDEN, 1,  1, 115 }
};
