/* The Drowned Bell, Honey War, Breakwater Express and Last Light.
 * Each crossing supplies nine small sprites and two sets of boss parts.
 * All coordinates here are in screen space, including during the dive. */
#define SEAL_X 146
#define BELL_CLAPPER_X (-24)
#define BELL_CLAPPER_Y 45
#define EYE_X (-17)
#define PRISM_X 0

static void cue(int16_t x, int16_t y)
{
    put(SPR_GLINT + ((g_time >> 2) & 3), x >> 4, y >> 4);
}

static void harpoon(int16_t x, int16_t y)
{
    /* A boss marks the lane in advance. Parking close to its muzzle must
     * never silence the guns. Ordinary foes still leave an escape gap. */
    if (g_boss || x > g_x + F(48))
        fire_round(O_HARPOON, x, y, -58, 0);
}

/* The queen and hornets use their own needles to crack the wax. The
 * target vanishes on the first hit. A missed window cancels the chain. */
static uint8_t crack_seal(orb_t *o)
{
    if (!within(o->x, F(SEAL_X), 9) || !within(o->y, g_late.seal_y, 11)) return 0;
    o->live = g_late.seal = 0;
    SMALL_BLAST(F(SEAL_X), g_late.seal_y);
    effect(FX_PICKUP);
    if (g_late.chain < 3) add_score(250U << g_late.chain++);
    if (g_boss) {
        g_late.lit = 1;
        /* Extend the normal opening at 84..146 by another 70 frames. */
        g_late.reward = (uint8_t)(217 - g_boss->age % 160);
    }
    return 1;
}

/* Called only for a rising shot marked by the water collision. Do not let
 * the ordinary body rectangle consume the shot before it reaches the
 * suspended clapper or the Warden's prism. */
static uint8_t bank_shot(shot_t *s)
{
    foe_t *f = g_boss;
    int16_t x, y;
    if (!f || f->vx || f->dying || g_late.bank ||
        (f->kind != K_BELL && f->kind != K_WARDEN) || boss_pose(f) != 2) return 0;
    if (f->kind == K_BELL) {
        x = f->x + F(BELL_CLAPPER_X);
        y = f->y + F(BELL_CLAPPER_Y);
    } else {
        x = f->x + F(PRISM_X);
        y = f->y;
    }
    if (s->x < x - F(9) && s->y >= y - F(9)) return 1;
    if (!within(s->x, x, 10) || !within(s->y, y, 10)) return 0;
    g_late.bank = 1;
    if (f->kind == K_BELL && g_late.chain < 3) {
        g_late.chain++;
        add_score(500);
    }
    hurt(f, f->kind == K_BELL ? 12 : 23, x, y, HIT_BANK);
    s->kind = S_NONE;
    effect(FX_PICKUP);
    return 1;
}

static void step_late_foe(foe_t *f)
{
    uint16_t t = f->age;
    int16_t delta;

    switch (f->kind) {
    case K_SHELLFISH:
        f->x -= 22;
        f->y = f->home + SIN(t * 2);
        if (t == 54 || t == 116) {
            if (f->home > F(90)) skimmer(f->x, f->y);
            else orb_at_player(f->x, f->y);
        }
        break;
    case K_BAT:
        f->x -= 45;
        f->y = f->home + SIN(t * 4) * 3;
        if (t == 39) aim_round(O_CHIME, f->x, f->y);
        break;
    case K_FISH:
        if (SURFACE == LIFT_RAIL) {
            /* The fish rise through the rail on the descent, then
             * dive out of the rafters as the lift climbs. */
            f->x -= 31;
            f->y = g_clock < LIFT_ASCENT ? F(185) - (int16_t)t * 24 : (int16_t)t * 24 - F(9);
            if (t == 54) aim_round(O_CHIME, f->x, f->y);
            if (t >= 130) f->kind = K_NONE;
            break;
        }
        /* Arc over the water and return to it. */
        f->x -= 39;
        if (t <= 96) {
            f->y = F(SURFACE + 4) - (SIN(t * 4 / 3) * (SURFACE - (f->home >> 4)) / 8);
        }
        if (t == 10 || t == 94) splash(f->x);
        if (t == 45) orb_at_player(f->x, f->y);
        if (t == 96) f->kind = K_NONE;
        break;
    case K_COURIER:
        f->x -= 38;
        if (t <= 84) f->y = f->home - F(12) + SIN(t * 2);
        if (t == 84) {
            g_late.seal = 150;
            g_late.seal_y = f->home;
        }
        if (t > 84) f->y -= 24;
        break;
    case K_HORNET:
        /* Move towards the pilot, then hold still for the entire tell.
         * The first seal opens on its own to teach the interaction. */
        f->x -= t < 44 ? 36 : t < 104 ? 0 : 44;
        if (t < 42 && g_clock >= 400) {
            delta = g_y - f->y;
            f->y += delta > 40 ? 40 : delta < -40 ? -40 : delta;
        }
        if (t == 84 || (t == 106 && !g_late.lit)) harpoon(f->x - F(8), f->y);
        break;
    case K_PORTER:
        f->x -= 42;
        f->y = f->home + SIN(t * 3) * 3;
        if (t == 32 && f->home > F(110) && g_reach) skimmer(f->x, f->y);
        else if (t == 40 && f->home < F(90)) aim_round(O_POLLEN, f->x, f->y);
        break;
    case K_BUNTING:
        f->x -= t < 60 ? 32 : 58;
        f->y = f->home + (f->home < F(80) ? 5 : -5) * SIN(t);
        if (t == 46) {
            if (f->home > F(80) && f->x > g_x + F(64))
                fire_round(O_ROCKET, f->x, f->y, -12, 0);
            else orb_at_player(f->x, f->y);
        }
        break;
    case K_CAR:
        f->x -= 22;
        if (t == 69 && f->x > g_x + F(64))
            fire_round(O_ROCKET, f->x - F(12), f->y - F(6), -12, 0);
        if (t == 123) harpoon(f->x - F(12), f->y - F(6));
        if (t == 90 && g_clock > 3400) skimmer(f->x, f->y);
        break;
    case K_SIGNAL:
        f->x -= t < 48 ? 34 : t < 128 ? 7 : 43;
        if (t == 64) harpoon(f->x, f->home);
        if (t == 84 && f->x > g_x + F(48))
            fire_round(O_ROCKET, f->x, f->home + (f->home < F(91) ? F(32) : -F(32)), -12, 0);
        break;
    case K_TENDER:
        f->x -= t < 44 ? 33 : t < 114 ? 6 : 47;
        if (t == 32) {
            /* The trailing tender reads the same sample as its partner. */
            if (f->vx) {
                f->vy = F(182) - g_late.lock;
                if (within(f->vy, g_late.lock, 16)) f->vy = 0;
            } else {
                g_late.lock = g_y;
                f->vy = g_late.lock;
            }
        }
        if (t == 74 && f->vy && f->x > g_x + F(48)) fire_round(O_PRISM, f->x, f->vy, -45, 0);
        break;
    case K_KEEPER:
        f->x -= 24;
        f->y = f->home + SIN(t * 3);
        if (t == 61 || t == 100) skimmer(f->x - F(8), f->y - F(12));
        break;
    case K_ECHO:
        f->x -= 45;
        f->y = f->home + SIN(t * 2) * 3;
        if (t == 34 && f->x > g_x + F(48)) fire_round(O_PRISM, f->x, f->y, -45, 0);
        break;
    }
}

static void draw_late_foe(const foe_t *f, int16_t x, int16_t y, uint8_t step)
{
    uint16_t t = f->age;
    uint8_t pose = step & 3;
    uint16_t id = SPR_LATE_FOE + ((f->kind - K_SHELLFISH) % 3) * 3;
    if (pose == 3) pose = 1;
    switch (f->kind) {
    case K_COURIER:
        if (t < 84) put(SPR_LATE_SEAL, x, y+12);
        break;
    case K_HORNET:
        pose = t < 42 ? 0 : t < 84 ? 1 : 2;
        if (pose == 1) cue(f->x - F(8), f->y);
        break;
    case K_SIGNAL:
        if (t >= 22 && t < 64) cue(f->x, f->home);
        if (t >= 42 && t < 84) cue(f->x, f->home + (f->home < F(91) ? F(32) : -F(32)));
        break;
    case K_TENDER:
        if (t >= 32 && t < 74 && f->vy)
            put(SPR_RING + ((g_time >> 3) & 3), x, f->vy >> 4);
        break;
    case K_CAR:
        if (t <= 175) cue(f->x - F(9), f->y + F(11));
        break;
    case K_KEEPER:
        if ((t >= 28 && t < 61) || (t >= 76 && t < 100)) cue(f->x - F(8), F(SURFACE));
        break;
    }
    put(id + pose, x, y);
}

/* Changes to timing and pose are latched at the start of the cycle.
 * Crossing half health during the warning never changes the announced shot. */
static void step_late_boss(foe_t *f, uint8_t t)
{
    int16_t x, y;
    int8_t i;
    uint8_t beat = (uint8_t)(f->age / 160);
    uint8_t odd = beat & 1;
    if (g_late.reward) g_late.reward--;
    if (t == 1) {
        g_late.phase = second_phase(f);
        g_late.lock = g_y;
        g_late.lit = 0;
        g_late.pulse = g_late.bank;
        g_late.bank = 0;
    }
    switch (f->kind) {
    case K_CANTOR:
        if (t == 49 || t == 69) {
            uint8_t quiet = g_late.phase ? beat % 3 : 1;
            for (i = 0; i < 3; i++)
                if (i != quiet) fire_round(O_CHIME, f->x - F(34), F(50 + 40*i), -40, 0);
            effect(FX_SHOT);
        }
        /* Close the marked lane after the last chord. The two aimed
         * shots then chase the pilot out of the gap. */
        if (t == 100 && f->x - F(15) > g_x + F(16))
            orb(f->x - F(15), g_late.lock, -40, 0);
        if (t == 121 || t == 139) orb_at_player(f->x - F(15), f->y);
        break;
    case K_BELL:
        /* The clapper docks at the bank target on each firing beat. */
        f->x = F(246) + SIN(f->age) * 2;
        if (t == 14 && !g_late.pulse)
            fire_round(O_MORTAR, f->x + F(BELL_CLAPPER_X), f->y + F(BELL_CLAPPER_Y),
                       -33, -58);
        if (t == 112 && !g_late.bank) orb_at_player(f->x - F(26), f->y + F(16));
        if (t == 70) {
            /* Centre the fan on the row marked at the start of the swing.
             * A stationary pilot cannot sit just above the highest bead. */
            int16_t reach, slope;
            x = f->x - F(26);
            y = f->y + F(16);
            reach = (x - g_x) >> 4;
            if (reach < 32) reach = 32;
            slope = ((g_late.lock - y) >> 4) * 36 / reach;
            if (slope < -36) slope = -36;
            if (slope > 36) slope = 36;
            for (i = -2; i <= 2; i++)
                fire_round(i ? O_CHIME : O_PINK, x, y, -36, slope + i * (g_late.phase ? 11 : 15));
            effect(FX_BLAST);
        }
        break;
    case K_PRESS:
        f->x = F(236) + SIN(f->age) * 2;
        i = (int8_t)(t % 80);
        if (t >= 80 && !g_late.phase) f->y = f->home;
        else if (i < 38) f->y = f->home - 5 * i;
        else if (i < 42) f->y = f->home - 48 * (42-i);
        else f->y = f->home;
        if (t == 42 || (t == 122 && g_late.phase)) {
            x = f->x + (t == 42 ? -F(26) : F(26));
            for (i = 0; i < 3; i++)
                fire_round(i == 1 ? O_POLLEN : O_MORTAR, x, f->y + F(14), -26 - 8*i, -53 + 11*i);
            splash(x);
            effect(FX_BLAST);
        }
        if (t == 87 || t == 109) orb_at_player(f->x, f->y);
        break;
    case K_QUEEN:
        f->y = f->home + SIN(f->age) * (g_late.phase ? 2 : 1);
        if (t == 1) {
            g_late.seal = 127;
            g_late.seal_y = F(49 + 34 * (beat % 3));
        }
        if (t == 42) g_late.lock = g_y;
        if (t == 84 || (t == 106 && !g_late.lit)) harpoon(f->x - F(35), g_late.lock);
        if (t == 130 && !g_late.lit) {
            for (i = -2; i < 2; i++) fire_round(O_POLLEN, f->x - F(24), f->y, -36, 14*i - 4);
        }
        if (t == 55 && g_late.phase) skimmer(f->x - F(32), f->y + F(21));
        break;
    case K_COUPLER:
        f->x = F(238) + SIN(f->age) * 2;
        if (t == 1 && !beat && g_late.cars == 3) g_late.reward = 84;
        if (t == 42 || t == 75) {
            if ((t == 42) != (g_late.phase && odd))
                skimmer(f->x - F(28), f->y + F(6));
            else if (f->x - F(18) > g_x + F(16))
                harpoon(f->x - F(18), g_late.lock);
        }
        if (t == 110 || t == 133) orb_at_player(f->x - F(20), f->y);
        break;
    case K_ENGINE:
        if (t == 42 || t == 54) {
            y = f->y - F(1);
            if (t == 54 && g_late.phase) y += odd ? F(32) : -F(32);
            if (t == 42) harpoon(f->x - F(49), y);
            else fire_round(O_ROCKET, f->x - F(49), y, -12, 0);
            effect(FX_MISSILE);
        }
        if (t == 70 && f->x - F(49) > g_x + F(16))
            harpoon(f->x - F(49), g_late.lock);
        break;
    case K_PILOT:
        /* Follow the opposite bank, then commit to the marked height. */
        if (t < 43 || t > 131) {
            y = F(182) - g_y - f->y;
            f->y += y > 24 ? 24 : y < -24 ? -24 : y;
            if (f->y < F(40)) f->y = F(40);
            if (f->y > F(136)) f->y = F(136);
        }
        f->x = F(237) + SIN(f->age) * 3;
        if (t == 43 || t == 58 || t == 73)
            fire_round(t == 58 ? O_PRISM : O_PINK, f->x - F(26), g_late.lock, -41, 0);
        if (t == 92 && g_late.phase && !within(g_late.lock, F(91), 8))
            orb(f->x - F(26), F(182) - g_late.lock, -45, 0);
        if (t == 108) orb_at_player(f->x - F(24), f->y);
        break;
    case K_WARDEN:
        f->x = F(237);
        /* The first bank of the previous opening returns as a skimmer. */
        if (t == 42) orb(F(196), g_late.lock, -45, 0);
        if (t == 56 && g_late.pulse) fire_round(O_SKIMMER, F(196), F(99), -35, 25);
        if (t == 70 && g_late.phase && !within(g_late.lock, F(91), 8))
            fire_round(O_PRISM, F(196), F(182) - g_late.lock, -45, 0);
        break;
    }
}

/* The body owns the coverage mask for every combination of poses. */
static void boss_layers(uint16_t id, int16_t x, int16_t y, uint8_t pose,
                        uint8_t motion, draw_t draw)
{
    draw(id, x, y);
    if (draw == cover) return;
    put_part(id + LATE_ATTACK + pose, x, y);
    put_part(id + LATE_MOTION + motion, x, y);
}

static uint8_t mechanism(const foe_t *f, uint8_t t, uint8_t pose)
{
    static const uint8_t wing[] = {0,1,2,3,4,5,4,3,2,1};
    static const uint8_t swing[] = {0,0,1,2,3,4,4,3,2,1};
    uint8_t n;

    switch (f->kind) {
    case K_CANTOR:
        return (f->age >> 2) % 6;
    case K_BELL:
        /* Two returns to the left stop, then lock the glowing clapper
         * at (-24,45) throughout the bank-shot window, including rewards. */
        if (pose == 2) return 5;
        if (t < 14 || t >= 74) return 0;
        return swing[(t-14)/3 % 10];
    case K_PRESS:
        /* Lift slowly, slam in four ticks, recoil. Alternate feet. */
        if (g_special) return wing[(t >> 2) % 10];
        if (t >= 80 && !g_late.phase) return 2;
        n = t % 80;
        n = n < 24 ? 2-n/12 : n < 38 ? 0 : n < 42 ? n-37 :
            n < 49 ? 5 : n < 61 ? 4-(n-49)/6 : 2;
        return t < 80 ? n : 5-n;
    case K_QUEEN:
        return wing[(f->age >> 1) % 10];
    case K_WARDEN:
        /* Spread the gauntlets for the crown, then close around the prism. */
        if (t < 42) return t / 7;
        if (t < 62) return 5;
        if (t < 87) return (86-t) / 5;
        return swing[(t-87)/7 % 10] >> 1;
    default:                            /* wheels and eccentric drive rods */
        return (f->age >> (g_special ? 1 : 2)) % 6;
    }
}

static void late_boss_picture(const foe_t *f, draw_t draw)
{
    uint16_t id = SPR_LATE_BOSS + LATE_BOSS_STRIDE * ((f->kind - K_CANTOR) & 1);
    int16_t x = f->x >> 4, y = f->y >> 4;
    uint8_t t, pose, motion;

    if (f->vx > ENTER_FRAMES / 2) return;
    if (draw == cover && f->kind != K_COUPLER) {
        /* All Pilot poses also share the same bounds and mask. */
        cover(id, x, y);
        return;
    }
    t = (uint8_t)(f->age % 160);
    pose = exposure(f,t);
    if (f->kind == K_PILOT) {
        /* Bank into a pursuit, level out for the three marked shots. */
        int16_t dy = F(182) - (g_special ? f->home * 2 : g_y + f->y);
        if (g_special && t > 88) dy = -dy;
        if (g_special || t < 43 || t > 131)
            pose = dy < -F(3) ? 1 : dy > F(3) ? 2 : 0;
        else pose = t >= 84 ? 2 : (t-43)%15 < 5;
        draw(id + pose,x,y);
        return;
    }
    motion = draw == cover ? 0 : mechanism(f,t,pose);
    if (f->kind == K_COUPLER) {
        boss_layers(id, x-(g_cars.dx[0]>>4), y-38+(g_cars.dy[0]>>4), pose, motion, draw);
        boss_layers(id, x-(g_cars.dx[1]>>4), y+10+(g_cars.dy[1]>>4), 2-pose, (motion+3)%6, draw);
        if (!g_cars.dy[0]) draw(SPR_COUPLING + pose, x, y);
    } else boss_layers(id, x, y, pose, motion, draw);
}

static void draw_late_cues(const foe_t *f)
{
    uint8_t t = (uint8_t)(f->age % 160);
    uint8_t beat = (uint8_t)(f->age / 160);
    uint8_t i;
    int16_t x = f->x;
    if (f->dying || f->vx || !t) return;

    switch (f->kind) {
    case K_CANTOR:
        if (t < 49) {
            uint8_t quiet = g_late.phase ? beat % 3 : 1;
            for (i = 0; i < 3; i++) if (i != quiet) cue(x - F(34), F(50 + 40*i));
        } else if (t < 100) cue(x - F(15), g_late.lock);
        break;
    case K_BELL:
        if (t < 70) cue(x - F(26), g_late.lock);
        if (t >= 84 && t <= 146 && !g_late.bank)
            cue(x + F(BELL_CLAPPER_X), f->y + F(BELL_CLAPPER_Y));
        break;
    case K_PRESS:
        if (t < 42) cue(x - F(26), f->y + F(14));
        if (g_late.phase && t >= 74 && t < 122) cue(x + F(26), f->y + F(14));
        break;
    case K_QUEEN:
        if (t >= 42 && t < 84) cue(x - F(35), g_late.lock);
        break;
    case K_COUPLER:
        if (t < 75) {
            if ((t < 42) != (g_late.phase && (beat & 1))) cue(x - F(28), f->y + F(6));
            else cue(x - F(18), g_late.lock);
        }
        break;
    case K_ENGINE:
        if (t < 42) cue(x - F(49), f->y - F(1));
        if (g_late.phase && t < 54) cue(x - F(49), beat & 1 ? F(145) : F(81));
        if (t < 70) cue(x - F(49), g_late.lock);
        if (t >= 84 && t <= 146) cue(x + F(EYE_X), f->y);
        break;
    case K_PILOT:
    case K_WARDEN:
        x = f->kind == K_WARDEN ? F(196) : x - F(26);
        if (t < 42) cue(x, g_late.lock);
        if (g_late.phase && t < 70 && !within(g_late.lock,F(91),8))
            cue(x, F(182) - g_late.lock);
        if (f->kind == K_WARDEN && g_late.pulse && t < 56)
            put(SPR_SKIMMER, 196, 99);
        break;
    }
}
