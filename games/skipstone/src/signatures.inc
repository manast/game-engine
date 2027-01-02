/* Each boss shows its ordinary rhythm first. The next phrase replaces
 * a volley, leaving the same six projectile slots and a way through.
 * The eel takes its cue from the surface instead of the phrase clock. */

/* Smooth 64-frame stroke out and back, in sixteenths of a pixel.
 * Keep the first 24 frames for a warning and land before beat 160. */
static int16_t stroke(uint8_t t)
{
    if (t <= 24 || t >= 152) return 0;
    return 127 - SIN(64 + (t - 24) * 2);
}

static void uncouple(foe_t *f, uint8_t t)
{
    uint8_t lead = (f->age / 640) & 1;
    int16_t rise = t < 24 || t >= 152 ? 0 :
                   t < 44 ? t - 24 : t > 132 ? 152 - t : 20;

    f->x = F(238) + SIN(f->age) * 2;
    g_cars.dy[0] = -F(rise);
    g_cars.dy[1] = rise * 10;
    /* Stagger the two runs. Keep the muzzle outside the central passage. */
    g_cars.dx[lead] = t >= 24 && t < 110 ? stroke(24 + (t - 24) * 3 / 2) * 5 : 0;
    g_cars.dx[!lead] = t >= 66 && t < 152 ? stroke(24 + (t - 66) * 3 / 2) * 4 : 0;
    if (t == 25 || t == 152) {
        SMALL_BLAST(f->x - F(18), f->y - F(5));
        effect(t == 25 ? FX_BLAST : FX_BOOM);
    }
    if (t == 44 || t == 79 || t == 108) {
        uint8_t car = t == 79 ? !lead : lead;
        fire_round(O_ROCKET, f->x - g_cars.dx[car] - F(39),
                   f->y + F(car ? 6 : -42) + g_cars.dy[car], -12, 0);
        effect(FX_MISSILE);
    }
}

static void tail_discharge(foe_t *f)
{
    int16_t x, y;
    if (f->dying || !g_special) return;
    if (--g_special != 12) return;
    eel_part(EEL_PARTS - 1, &x, &y);
    if (y >= EEL_DEEP || within(x, g_x, 44)) return;
    fire_round(O_VOLT, x, y, -34, -9);
    fire_round(O_VOLT, x, y, 34, -9);
    lightning();
    effect(FX_BLAST);
}

/* The small flash is anchored to the firing part, or to the exact lane
 * that has already been chosen. Nothing samples a fresh aim at release. */
static void signature_cues(const foe_t *f)
{
    uint8_t t = (uint8_t)(f->age % 160);
    int16_t x = f->x, y = f->y;
    if (f->dying) return;
    switch (f->kind) {
    case K_EEL:
        eel_part(EEL_PARTS - 1, &x, &y);
        if (g_special > 12 && y < EEL_DEEP) cue(x, y);
        return;
    case K_FOUNDER:
        if (t < 92) {
            uint8_t i;
            for (i = 0; i < 4; i++) {
                uint8_t hit = 43 + 16 * i;
                if (t < hit && t + 38 >= hit) cue(F(185 - 43*i), F(SURFACE));
            }
        }
        return;
    case K_QUEEN:
        if (t >= 38 && t < 60) cue(x - F(35), g_mark);
        return;
    case K_BELL:
        if (t >= 84 && t <= 146 && !g_late.bank)
            cue(x + F(BELL_CLAPPER_X), y + F(BELL_CLAPPER_Y));
        y += F(BELL_CLAPPER_Y);
        x += F(BELL_CLAPPER_X);
        break;
    case K_COUPLER:
        if (t > 24) return;
        x -= F(18);
        break;
    case K_PILOT:
    case K_WARDEN:
        if (t < 42) {
            cue(x - F(40), g_mark);
            if (!within(g_mark, F(91), 10)) cue(x - F(40), F(182) - g_mark);
        }
        return;
    case K_CANTOR:
        if (t < 32) {
            cue(x - F(34), F(50));
            cue(x - F(34), F(130));
        }
        return;
    case K_ENGINE:
        x -= F(49);
        y = g_mark;
        break;
    default:
        x -= F(f->half_w - 6);
        break;
    }
    if (t < 32) cue(x, y);
}

/* One shared clock, with a different physical action for each silhouette.
 * Positions return to their ordinary paths before the next phrase. */
static void signature(foe_t *f, uint8_t t)
{
    int16_t a = stroke(t), x, y;
    int8_t i;
    if (t == 1) {
        effect(FX_MISSILE);
        g_mark = g_y;
        if (f->kind >= K_CANTOR) {
            g_late.pulse = g_late.bank;
            g_late.bank = g_late.lit = 0;
        }
    }
    if (g_late.reward) g_late.reward--;
    switch (f->kind) {
    case K_CRAB:                       /* side-step, scissors, retreat */
        f->x = F(230) + SIN((f->age >> 1) + 64) * 2 - 5*a;
        if (t == 32 || t == 106) {
            fire_round(O_FIN, f->x - F(42), f->y - F(12), -30, -16);
            skimmer(f->x - F(42), f->y - F(10));
        }
        break;
    case K_ANGLER:                     /* dive, then spit from below */
        f->y = f->home + (SIN(f->age) >> 1) * 6 + a*4;
        if (t == 38 || t == 58 || t == 78) skimmer(f->x - F(34), f->y);
        if (t == 98 || t == 118)
            fire_round(O_FIN, f->x - F(32), f->y, -35, t == 98 ? -24 : -8);
        break;
    case K_GALLEON:                    /* wake of the rolling broadside */
        f->y = f->home + (SIN(f->age) >> 1) - a;
        if (t >= 36 && t <= 84 && !((t - 36) & 15)) {
            i = (t - 36) >> 4;
            x = f->x + F(34 - 17*i);
            SPARK(x, f->y + F(20));
            fire_round(O_VOLT, x, f->y + F(20), -42, -27 + 10*i);
            effect(FX_BOOM);
        }
        if (t == 102) lightning();
        break;
    case K_LADLE:                      /* spill a curtain on the backswing */
        f->x = F(230) + SIN((uint8_t)(f->age * 2 / 3) + 64) * 2 - 5*a;
        f->y = f->home + (SIN(f->age) >> 1) * 3;
        if (t >= 72 && t <= 136 && !(t & 7)) lava(f->x - F(51), f->y + F(12), -7, 0);
        if (t == 36) fire_round(O_SAW, f->x - F(48), f->y, -15, 3);
        break;
    case K_FOUNDER:                    /* sequential vents march towards the bow */
        if (t >= 43 && t <= 91 && !((t - 43) & 15)) {
            i = (t - 43) >> 4;
            lava(F(185 - 43*i), F(SURFACE + 5), 0, -70);
            effect(FX_BLAST);
        }
        if (t == 109) fire_round(O_SAW, f->x - F(26), f->y, -18, 0);
        break;
    case K_KOI:                        /* breach and scatter scales */
        f->x = F(232) + SIN((f->age >> 1) + 64) * 2 - 3*a;
        f->y = f->home + (SIN(f->age * 2) * (254 - a) >> 6) - 2*a;
        if (t == 42 || t == 128) splash(f->x);
        if (t == 78 || t == 110)
            for (i = 0; i < 3; i++)
                fire_round(O_PETAL, f->x - F(50), f->y, -36, 16 + 17*i);
        break;
    case K_FOX:                        /* the two bells close a pincer */
        f->x = F(238) + SIN(f->age + 64);
        f->y = f->home + SIN(f->age) * 3;
        if (t == 33 || t == 80) {
            fire_round(O_WISP, f->x - F(45), f->y + F(29), -32, -20);
            fire_round(O_WISP, f->x + F(45), f->y - F(29), -44, 20);
        }
        if (t == 57 || t == 104) fire_round(O_PETAL, f->x, f->y, -37, 0);
        break;
    case K_CANTOR:                     /* both outer pipes, then the centre */
        if (t == 32 || t == 104) {
            fire_round(O_CHIME, f->x - F(34), F(50), -42, 0);
            fire_round(O_CHIME, f->x - F(34), F(130), -42, 0);
        }
        if (t == 68) fire_round(O_CHIME, f->x - F(34), F(90), -42, 0);
        break;
    case K_BELL:                       /* long pendulum and a peal from each side */
        f->x = F(246) + SIN(f->age) * 2 - 4*a;
        /* The chain reaches the top row. A lift would clip the whole
         * casting, forcing the slow per-pixel path for 128 rows. */
        f->y = f->home;
        if (t == 44 || t == 117) {
            if (t == 44 && g_late.pulse) break;
            if (t == 117 && g_late.bank) break;
            for (i = -1; i <= 1; i++)
                fire_round(O_CHIME, f->x + F(BELL_CLAPPER_X), f->y + F(BELL_CLAPPER_Y),
                           -39, -7 + i*16);
        }
        break;
    case K_PRESS:                      /* running jump, then land in the lake */
        f->x = F(236) + SIN(f->age) * 2 - a*4;
        f->y = f->home - a*3;
        if (t == 72 || t == 92) fire_round(O_POLLEN, f->x - F(24), f->y, -30, 0);
        if (t == 138) {
            splash(f->x - F(24));
            fire_round(O_MORTAR, f->x - F(24), f->y, -38, -44);
            effect(FX_BLAST);
        }
        break;
    case K_QUEEN:                      /* intercept the sting to stop the swarm */
        /* Keep the 140x116 wings entirely inside the aperture. */
        f->x = F(246) - 3*a;
        f->y = f->home + SIN(f->age);
        if (t == 1) {
            g_late.seal = 115;
            g_late.seal_y = F(83);
        }
        if (t == 38) g_mark = g_y;
        if (t == 60) harpoon(f->x - F(35), g_mark);
        if (t >= 104 && t <= 136 && !(t & 7) && !g_late.lit)
            fire_round(O_POLLEN, f->x - F(30), f->y, -39, (int16_t)(t - 120));
        break;
    case K_COUPLER:
        uncouple(f, t);
        break;
    case K_ENGINE:                     /* plough charge, then fire on the way back */
        f->x = F(246) - a*6;
        if (t == 33) fire_round(O_ROCKET, f->x - F(49), g_mark, -12, 0);
        if (t == 90) effect(FX_ROAR);
        if (t == 112 || t == 134) skimmer(f->x - F(49), f->y);
        break;
    case K_PILOT:                      /* break formation and cross the mirror */
        f->x = F(237) + SIN(f->age) * 3 - 3*a;
        if (t == 1) f->home = f->y;
        f->y = f->home + (((F(182) - 2*f->home) >> 4) * a >> 4);
        if (t == 42 || t == 82) {
            fire_round(O_PRISM, f->x - F(35), g_mark, -48, 0);
            if (!within(g_mark, F(91), 10))
                fire_round(O_PRISM, f->x - F(35), F(182) - g_mark, -48, 0);
        }
        break;
    case K_WARDEN:                     /* suspend a crown of glass, then release */
        if (t == 42) {
            x = f->x - F(40);
            for (i = -2; i <= 2; i++) {
                y = g_mark + F(28*i);
                if (y > F(20) && y < F(162)) fire_round(O_PRISM, x, y, -48, 0);
            }
        }
        if (t == 96 && g_late.pulse) fire_round(O_SKIMMER, F(196), F(99), -35, 25);
        break;
    }
}
