/* Host gameplay checks. No VGA, audio driver, disk access or wall clock.
 * cc -O2 -Iengine/include tests/test_skipstone.c -o build/test_skipstone
 */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../games/skipstone/src/game.c"

uint16_t g_time;
int16_t g_surface = 148;
uint8_t g_full, g_heavy, g_reach;
static unsigned enters, departures, endings, items;
static unsigned drawn[SPRITE_COUNT];
static int16_t hull_y, fire_y;
struct script g_script;
static int pressed, held, diagonal;

int retro_key_down(uint8_t key) { return key == held || key == diagonal; }
int retro_key_pressed(uint8_t key) { return key == pressed; }
static unsigned sounds[FX_COUNT];
void effect(uint8_t id) { assert(id < FX_COUNT); sounds[id]++; }
void music(uint8_t id) {}
void lightning(void) {}
void set_time_of_day(uint8_t id) {}
void set_lake(uint8_t id) {}
void blackout(uint8_t id, uint8_t dim) {}
void stage_enter(void) { enters++; }
void stage_depart(void) { departures++; }
void continue_dim(uint8_t dim) {}
void stage_cross(uint8_t palette) { assert(g_reach); enters++; }
uint8_t stage_load(uint8_t stage) { g_reach = 0; return 1; }
void fail(void) { abort(); }
uint8_t front_game(void) { return 1; }
void front_over(uint32_t score) { abort(); }
void front_victory(uint32_t score)
{
    assert(g_stage == STAGES-1 && g_reach && !g_boss);
    endings++;
}
void front_draw(void) {}
void clip_rows(int16_t top, int16_t bottom)
{
    assert(top >= 0 && top < bottom && bottom <= ROWS);
}
int16_t left_edge(uint16_t id) { return 0; }
void cover(uint16_t id, int16_t x, int16_t y) {}
void put_part(uint16_t id, int16_t x, int16_t y) { put(id,x,y); }
int mark_boss(uint8_t boss, int16_t x, int16_t y) { return 1; }
void cover_boss(uint8_t id, int16_t x, int16_t y) {}
void put(uint16_t id, int16_t x, int16_t y)
{
    assert(id < SPRITE_COUNT && ++items <= 160);
    drawn[id]++;
    if (id == SPR_WRECK) hull_y = y;
    if (id == SPR_FIRE_TRAIL || id == SPR_FIRE_TRAIL + 1) fire_y = y;
    if (id >= SPR_LATE_FOE) assert(g_stage >= 4);
    if (id == SPR_LATE_SEAL) assert(g_stage == 5 || g_stage == 6);
}
void put_text(uint8_t id, int16_t x, int16_t y) {}
void put_number(uint32_t value, int16_t right, int16_t y) {}
int16_t put_string(const char *text, int16_t x, int16_t y, uint8_t middle) { return x; }

static void kill_at(uint16_t second)
{
    foe_t *f = spawn(K_BEETLE, 70);
    assert(f);
    g_clock = second * 70;
    hurt(f, 10, f->x, f->y, HIT_NORMAL);
}

static void switch_to(int key, uint8_t weapon, uint8_t rank)
{
    pressed = key;
    step_player();
    pressed = 0;
    assert(g_weapon == weapon && ACTIVE_RANK == rank);
}

/* Run the actual handoff so the reward sees the new section's pod cap. */
static void enter_second_section(void)
{
    assert(!g_reach);
    g_part = P_CROSS;
    g_part_time = CROSS_FRAMES - 1;
    step_stage();
    assert(g_reach && g_part == P_FLY && g_gift.live);
}

static void progression(void)
{
    game_start(0, 0);
    g_x = F(60);
    switch_to(KEY_X, G_SKIP, 1);
    fire();
    assert(g_shots[0].kind == S_BOLT && !g_shots[1].kind && !g_gift.live);
    kill_at(4);                          /* very first kill */
    assert(g_gift.live == G_POD + 1);
    take_gift();
    assert(g_pods == 1 && g_weapon == G_SKIP && ACTIVE_RANK == 1);
    kill_at(11);
    kill_at(29);
    assert(!g_gift.live);
    kill_at(30);
    assert(g_gift.live == G_SKIP + 1);
    take_gift();
    kill_at(45);
    assert(g_gift.live == G_FAN + 1);
    take_gift();
    assert(g_weapon == G_FAN && ACTIVE_RANK == 1);
    switch_to(KEY_SPACE, G_SKIP, 2);
    switch_to(KEY_X, G_FAN, 1);
    assert(!g_rank[G_HOMING] && !g_rank[G_LANCE]);
    kill_at(61);
    take_gift();
    assert(g_shield == SHIELD_TIME);
    g_safe = 0;
    hit_player();
    assert(!g_shield && g_lives == 2 && g_pods == 1);
    enter_second_section();
    assert(g_gift.live == G_POD + 1);
    take_gift();
    assert(g_pods == 2 && g_weapon == G_FAN && ACTIVE_RANK == 1);
    assert(!g_rank[G_HOMING] && !g_rank[G_LANCE] && resupply() == G_HOMING);
    g_safe = 0;
    hit_player();
    assert(g_lives == 1 && g_pods == 1 && g_rank[G_FAN] == 1 && g_rank[G_SKIP] == 2);
    kill_at(90);
    assert(g_gift.live == G_HOMING + 1);
    take_gift();
    assert(g_weapon == G_HOMING && ACTIVE_RANK == 1 && !g_rank[G_LANCE]);
    kill_at(118);
    assert(g_gift.live == G_POD + 1);
    take_gift();
    next_stage();
    assert(g_pods == 2 && g_weapon == G_HOMING && ACTIVE_RANK == 1);
    kill_at(11);
    assert(g_gift.live == G_LANCE + 1);
    take_gift();
    kill_at(30);
    assert(g_gift.live == G_SKIP + 1);  /* both pods survived */
    take_gift();
    assert(g_weapon == G_SKIP && ACTIVE_RANK == 3);
    kill_at(45);
    assert(g_gift.live == G_HOMING + 1);
    take_gift();
    assert(g_weapon == G_HOMING && ACTIVE_RANK == 2);
    kill_at(61);
    take_gift();
    enter_second_section();
    assert(g_gift.live == G_LANCE + 1);
    take_gift();
    assert(g_weapon == G_LANCE && ACTIVE_RANK == 2);
    kill_at(90);
    assert(g_gift.live == G_FAN + 1);
    take_gift();
    assert(g_weapon == G_FAN && ACTIVE_RANK == 2);

    game_start(0, 0);
    assert(!g_rank[G_LANCE] && !g_rank[G_FAN] && !g_rank[G_HOMING]);
    kill_at(44);                        /* missed the first window */
    assert(g_gift.live == G_SKIP + 1);
    take_gift();
    kill_at(44);
    assert(!g_gift.live);
}

static void pod_recovery(void)
{
    unsigned stage;
    for (stage = 0; stage < STAGES; stage++) {
        game_start(0, (stage + (stage >= 3)) * STAGE_SCENE);
        if (stage < 2) {
            kill_at(stage ? 30 : 4);
            assert(g_gift.live == G_POD + 1);
            g_gift.live = 0;                 /* let the early pod escape */
        }
        enter_second_section();
        assert(g_gift.live == G_POD + 1);
        take_gift();
        assert(g_pods == 1 && POD_LIMIT == 2);

        /* With all guns unlocked, the last drop repairs a lost pod. */
        memset(g_rank, 1, sizeof(g_rank));
        g_pods = 2;
        assert(resupply() == g_weapon);
        g_safe = 0;
        hit_player();
        assert(g_pods == 1);
        kill_at(GIFT_AT(ROUTE_GIFTS - 1) / 70);
        assert(g_gift.live == G_POD + 1);
        take_gift();
        assert(g_pods == 2);
    }
}

/* Collect the actual route in order, including the midboss gem between
 * the two halves. Raising the ceiling alone never grants a free rank. */
static void perfect_route(void)
{
    static const uint8_t expected[STAGES][WEAPONS] = {
        { 2, 1, 0, 2 }, { 3, 3, 2, 3 }, { 4, 4, 4, 4 }, { 4, 4, 4, 4 },
        { 5, 5, 5, 5 }, { 5, 5, 5, 5 }, { 5, 5, 5, 5 }, { 5, 5, 5, 5 }
    };
    unsigned stage, i, gun;
    game_start(0, 0);
    for (stage = 0; stage < STAGES; stage++) {
        if (stage) {
            next_stage();
            assert(!memcmp(g_rank, expected[stage - 1], sizeof(g_rank)));
        }
        for (i = 0; i < ROUTE_GIFTS; i++) {
            if (i == 4) {
                enter_second_section();
                take_gift();
            }
            kill_at(GIFT_AT(i) / 70);
            assert(g_gift.live && g_gift.live <= GIFTS);
            take_gift();
            for (gun = 0; gun < WEAPONS; gun++)
                assert(g_rank[gun] <= expected[stage][gun]);
        }
        assert(!memcmp(g_rank, expected[stage], sizeof(g_rank)));
        assert(g_pods == 2);
    }
}

static void rank_caps(void)
{
    static const uint8_t limits[] = { 3, 3, 4, 4, 5, 5, 5, 5 };
    unsigned stage, slot, kind, gun;
    assert(MAX_LEVEL == 5);
    game_start(0, 0);
    for (stage = 0; stage < STAGES; stage++) {
        if (stage) next_stage();
        assert(rank_limit() == limits[stage]);
        for (slot = 0; slot < ROUTE_GIFTS; slot++)
            if (rewards[stage][slot] < WEAPONS && rewards[stage][slot] != G_FAN) break;
        assert(slot < ROUTE_GIFTS);
        kind = rewards[stage][slot];
        assert(kind < WEAPONS && kind != G_FAN);
        memset(g_rank, 0, sizeof(g_rank));
        g_weapon = kind;
        g_rank[G_SKIP] = g_rank[kind] = limits[stage];

        /* A capped duplicate cannot unlock an unseen weapon. */
        drop_gift(slot, F(200), F(70));
        assert(g_gift.live == kind + 1);
        take_gift();
        assert(ACTIVE_RANK == limits[stage] && g_label.name == G_BONUS);
        for (gun = G_FAN; gun < WEAPONS; gun++)
            if (gun != kind) assert(!g_rank[gun]);

        /* Once Fan has been earned, the same gem restores its last rank. */
        g_rank[G_FAN] = limits[stage] - 1;
        drop_gift(slot, F(200), F(70));
        assert(g_gift.live == G_FAN + 1);
        take_gift();
        assert(g_weapon == G_FAN && ACTIVE_RANK == limits[stage]);
        if (limits[stage] == 4) assert(g_label.name == G_FOUR + G_FAN);
        if (limits[stage] == 5) assert(g_label.name == G_FIVE + G_FAN);
        g_safe = 0;
        hit_player();
        assert(ACTIVE_RANK == limits[stage] - 1 && g_rank[G_SKIP] == limits[stage]);
    }
}

static void recovery(void)
{
    unsigned stage, i;
    game_start(0, 0);
    for (stage = 0; stage < STAGES; stage++) {
        unsigned shields = 0;
        if (stage) next_stage();
        for (i = 0; i < ROUTE_GIFTS; i++) {
            if (i == 4) {
                enter_second_section();
                g_gift.live = 0;
            }
            if (i) assert(GIFT_AT(i) > GIFT_AT(i - 1));
            kill_at(GIFT_AT(i) / 70);
            assert(g_gift.live && g_gift.live <= GIFTS);
            shields += (g_gift.live == G_SHIELD + 1);
            if (stage < 3 && i + 1 == ROUTE_GIFTS) {
                /* Every earlier gem escaped. Recover only the first
                 * missing gun available on this crossing. */
                assert(g_gift.live == stage + 2);
                take_gift();
                assert(g_weapon == stage + 1 && ACTIVE_RANK == 1);
            } else g_gift.live = 0;
            if (!stage) assert(!g_rank[G_LANCE]);
            if (stage < 2) assert(!g_rank[G_HOMING]);
        }
        assert(shields == 1 && !g_pods);
        kill_at(130);
        assert(!g_gift.live);
    }

    for (stage = 0; stage < STAGES; stage++) {
        unsigned duration = (stage == 0 ? 21 : 12) * 70;
        if (!stage) game_start(0, 0);
        else next_stage();
        kill_at(61);
        take_gift();
        assert(g_shield == duration);
        for (i = 1; i < duration; i++) step_player();
        assert(g_shield == 1);
        step_player();
        assert(!g_shield);
    }
}

static void first_shield(void)
{
    unsigned i, volley = 0;

    /* Earliest possible pickup. Run the real waves, warning, entrance
     * and attacks, simulating a pilot who dodges every shot. */
    game_start(0, 61 * 70);
    kill_at(61);
    take_gift();
    for (i = 0; i < 21 * 70; i++) {
        g_safe = 2;
        g_time++;
        game_step();
        if (!volley && g_boss && !g_boss->vx) {
            unsigned j;
            assert(g_boss->kind == K_CRAB);
            for (j = 0; j < ORBS; j++) if (g_orbs[j].live) volley = i;
        }
        if (volley && i == volley + 5 * 70) {
            assert(g_shield);
            g_safe = 0;
            hit_player();
            assert(!g_shield && g_lives == 2);
            return;
        }
    }
    assert(0 && "Shield must cover the Crab's opening attacks");
}

static void bonus_burst(void)
{
    game_start(0, 160000);
    g_x = F(65);
    g_y = F(100);
    g_pods = 2;
    memset(g_rank, MAX_LEVEL, sizeof(g_rank));
    g_rank[G_LANCE]--;
    drop_gift(0, g_x, g_y);
    assert(g_gift.live == G_LANCE + 1 && g_gift.x >= g_x + F(72));
    take_gift();
    assert(ACTIVE_RANK == MAX_LEVEL && g_score == 500);
    orb(g_x + F(18), g_y, 0, 0);
    orb(g_x, g_y - F(19), 0, 0);
    orb(g_x + F(14), g_y + F(14), 0, 0);
    drop_gift(0, g_x, g_y);
    take_gift();
    assert(!g_orbs[0].live && g_orbs[1].live && g_orbs[2].live);
    assert(g_score == 1600 && !g_shield && g_label.name == G_BONUS);
    g_safe = g_pods = 0;
    orb(g_x, g_y, 0, 0);
    step_dangers();
    assert(g_lives == 1);
}

static void shaft_gift(void)
{
    unsigned before;
    foe_t *f;
    uint8_t gem;
    game_start(1, 5 * STAGE_SCENE + 118 * 70 - 1);     /* just before the last supply window */
    assert(GIFT_AT(4) == 90 * 70 && GIFT_AT(5) == 118 * 70);
    g_clock = LIFT_EXIT - 1;
    f = spawn(K_BEETLE, 70);
    assert(f);
    hurt(f, 10, f->x, f->y, HIT_NORMAL);
    gem = g_gift.live;
    before = enters;
    game_step();
    assert(g_clock == LIFT_EXIT && enters == before + 1);
    assert(gem && g_gift.live == gem && g_gift.x == F(300) - 14);
}

static void cathedral_route(void)
{
    static const uint16_t at[] = { LIFT_GALLERY, LIFT_ASCENT, LIFT_EXIT };
    static const uint8_t path[] = { SHAFT, GALLERY, SHAFT, PANORAMA };
    unsigned i, j;
    for (i = 0; i < 3; i++) {
        unsigned fades, loads;
        game_start(1, 5 * STAGE_SCENE + at[i] - CROSS_FRAMES - 1);
        assert(game_passage() == path[i]);
        fades = departures;
        loads = enters;
        for (j = 0; j < CROSS_FRAMES; j++) {
            g_time++;
            game_step();
            assert(departures == fades + 1 && enters == loads);
            assert(game_passage() == path[i]);
        }
        /* The held picture must not reset a pickup or player progress. */
        game_gift(G_POD, F(300), F(64));
        g_score = 500;
        g_speed = 3;
        game_step();
        assert(g_clock == at[i] && game_passage() == path[i+1]);
        assert(enters == loads + 1 && departures == fades + 1);
        assert(g_gift.live == G_POD + 1 && g_gift.x == F(300) - 14);
        assert(g_score == 500 && g_speed == 3 && !g_boss);
        game_start(1, 5 * STAGE_SCENE + at[i]);
        assert(game_passage() == path[i+1]);
    }
    game_start(1, 5 * STAGE_SCENE + LIFT_EXIT);
    for (i = 0; i < 8 * 70; i++) {
        assert(g_part == P_FLY && game_passage() == PANORAMA);
        g_time++;
        game_step();
    }
    assert(g_part == P_BOSS && g_clock == BELL_WARNING);
}

static void weapon_fire(void)
{
    unsigned rank, weapon, volley, i;
    for (rank = 1; rank <= MAX_LEVEL; rank++) {
        for (weapon = 0; weapon < WEAPONS; weapon++) {
            game_start(0, 100000);
            g_x = F(60);
            g_weapon = weapon;
            ACTIVE_RANK = rank;
            for (volley = 0; volley < 2; volley++) {
                unsigned banks = 0, missiles = 0;
                memset(g_shots, 0, sizeof(g_shots));
                g_reload = 0;
                fire();
                if (weapon == G_LANCE) {
                    assert(g_beam == rank && !g_shots[0].kind);
                    continue;
                }
                assert(g_shots[0].kind == S_BOLT && g_shots[0].rank == rank);
                for (i = 1; i < SHOTS; i++) {
                    banks += g_shots[i].kind == S_SKIP;
                    missiles += g_shots[i].kind == S_MISSILE;
                }
                assert(g_reload >= 9 && (rank > 1 || g_reload >= 15));
                if (weapon == G_SKIP && rank == 1) assert(g_reload == 16);
                fire();
                assert(g_volley == volley + 1);   /* no extra shot during cooldown */
                if (rank < 4) continue;
                if (weapon == G_SKIP) assert(banks == (rank == 5 || !volley ? 2 : 1));
                if (weapon == G_FAN) assert(banks == (rank == 5 ? 6 : 4));
                if (weapon == G_HOMING) assert(missiles == (rank == 5 && !volley ? 3 : 2));
            }
        }
    }

    /* A full Fan gets first claim on the seven boss slots. */
    game_start(0, 100000);
    spawn(K_BELL, 69);
    g_pods = 2;
    g_weapon = G_FAN;
    ACTIVE_RANK = 5;
    fire();
    for (i = 1; i < BOSS_SHOTS; i++) assert(g_shots[i].kind == S_SKIP);
    for (; i < SHOTS; i++) assert(!g_shots[i].kind);
}

static void rank_art(void)
{
    unsigned rank;
    for (rank = 1; rank <= MAX_LEVEL; rank++) {
        unsigned pair = (rank - 1) * 2;
        game_start(0, 100000);
        g_x = F(60);
        g_safe = 0;
        ACTIVE_RANK = rank;
        shoot(S_BOLT, F(180), F(90), 112, 0);
        shoot(S_SKIP, F(130), F(110), 96, 48);
        shoot(S_SKIP, F(130), F(70), 96, -48);
        shoot(S_MISSILE, F(200), F(100), 40, 24);
        g_shots[3].trail[0].x = F(188);
        g_shots[3].trail[0].y = F(96);
        g_shots[3].trail[1].x = F(182);
        g_shots[3].trail[1].y = F(94);
        g_weapon = G_LANCE;   /* shots retain the rank they left with */
        ACTIVE_RANK = rank == MAX_LEVEL ? 1 : rank + 1;
        fire();
        items = 0;
        memset(drawn, 0, sizeof(drawn));
        game_draw();
        assert(drawn[SPR_BOLT + rank - 1] == 1);
        assert(drawn[SPR_BANK + pair] && drawn[SPR_BANK + pair + 1]);
        unsigned plume = rank == 1 ? SPR_PUFF : SPR_PLUME + pair - 2;
        assert(drawn[plume] && drawn[plume + 1]);
        assert(drawn[SPR_BEAM + (ACTIVE_RANK - 1) * 2 + ((g_time >> 1) & 1)]);
        g_heavy = 1;
        draw_smoke(&g_shots[3]);
        assert(drawn[plume] == 2 && drawn[plume + 1] == 1);
        g_heavy = 0;
    }
}

static void bombs(void)
{
    unsigned i;
    foe_t *a, *b, *c;
    game_start(0, 0);
    pressed = KEY_C;
    step_bomb();
    assert(!g_bomb.age && g_bombs == 2);    /* flying in */
    g_x = F(60);
    g_safe = 0;
    g_shield = 200;
    game_step();
    assert(g_bomb.age == 1 && g_bombs == 1);
    hit_player();
    assert(!g_ship_lost && g_shield == 199);
    a = spawn(K_BEETLE, 70);
    b = spawn(K_MASK, 80);
    c = spawn(K_JELLY, 40);
    assert(a && b && c);
    a->x = F(24);
    b->x = F(295);
    c->x = F(321);
    g_clock = 11 * 70;
    for (i = 0; i < ORBS; i++) g_orbs[i].live = O_PRISM;
    step_bomb();                           /* no second bomb mid-flight */
    pressed = 0;
    held = KEY_C;
    while (g_bomb.age < BOMB_PULSE - 1) step_bomb();
    assert(a->kind && b->kind && !g_score && g_orbs[0].live);
    step_bomb();
    for (i = 0; i < ORBS; i++) assert(!g_orbs[i].live);
    assert(!a->kind && !b->kind && c->kind && g_score == 550);
    assert(g_gift.live == G_POD + 1);
    c->x = F(300);
    g_orbs[0].live = O_PINK;
    for (i = 0; i < BOMB_END; i++) {
        items = 0;
        drawn[SPR_BOMB_WAVE] = 0;
        game_draw();
        if (i == 11) assert(drawn[SPR_BOMB_WAVE] >= 6);
        step_bomb();
    }
    assert(c->kind && g_orbs[0].live && !g_bomb.age && g_bombs == 1);
    held = 0;
    pressed = KEY_C;
    g_part = P_CROSS;
    step_bomb();
    g_part = P_BOSS;
    step_bomb();
    a = spawn(K_CRAB, 70);
    step_bomb();
    assert(a && a->vx && g_bombs == 1);   /* no waste in the warning or entrance */
    a->vx = 0;
    a->x = F(220);
    g_x = F(280);
    step_bomb();
    assert(g_bombs == 0 && g_bomb.age);
    for (i = 0; i < BOMB_END; i++) step_bomb();
    assert(a->hp == 378 && !g_bomb.age);
    pressed = 0;
    next_stage();
    assert(g_bombs == 1);
    next_stage();
    next_stage();
    next_stage();
    assert(g_bombs == 3);
}

static void nova(void)
{
    foe_t *first, *second;
    game_start(0, 100000);
    first = spawn(K_BAT, 80);
    second = spawn(K_BAT, 80);
    first->x = F(48);
    second->x = F(64);
    ACTIVE_RANK = 5;
    shoot(S_BOLT, F(40), F(80), 128, 0);
    g_weapon = G_FAN;  /* changing guns cannot alter an in-flight shot */
    g_time = 0;
    step_shots();
    assert(!first->kind && g_shots[0].kind == S_BOLT && g_shots[0].rank == 1);
    for (g_time = 1; g_time <= 2; g_time++) step_shots();
    assert(!second->kind && !g_shots[0].kind);
}

static void projectiles(void)
{
    orb_t *o;
    unsigned i;
    game_start(0, 0);
    g_x = F(44);
    g_y = F(138);
    o = fire_round(O_SKIMMER, F(200), F(SURFACE - 1), -35, 25);
    step_round(o);
    assert(o->vy < 0 && o->y < F(SURFACE));
    o->live = 0;
    o = fire_round(O_HARPOON, F(200), F(60), -60, 0);
    for (i = 0; i < 14; i++) step_round(o);
    assert(o->x == F(200) - 14 * 15);
    step_round(o);
    assert(o->x == F(200) - 14 * 15 - 60);
    o->live = 0;
    o = fire_round(O_WISP, F(200), F(70), -32, 0);
    for (i = 0; i < 42; i++) step_round(o);
    g_y = F(28);
    step_round(o);
    assert(o->vy == 22);
    o->live = 0;
    o = fire_round(O_SPLITTER, F(240), F(80), -28, 0);
    for (i = 0; i < 34; i++) step_round(o);
    assert(o->live == O_SHARD && g_orbs[1].live == O_SHARD);
    assert(o->vy < 0 && g_orbs[1].vy > 0);
    memset(g_orbs, 0, sizeof(g_orbs));
    o = fire_round(O_SPLITTER, g_x + F(64), F(80), -28, 0);
    o->age = 33;
    step_round(o);
    assert(!g_orbs[1].live && !o->vy);
    o->live = 0;
    o = fire_round(O_SPLITTER, F(240), F(80), -28, 0);
    for (i = 1; i < ORBS; i++) orb(0, 0, 0, 0);
    o->age = 33;
    step_round(o);
    assert(!o->vy && o->live == O_SHARD);
    for (i = 1; i < ORBS; i++) assert(g_orbs[i].live == O_PINK);
}

static void stage_rounds(void)
{
    unsigned i;
    orb_t *o;
    game_start(1, 0);
    for (i = O_FIN; i < ROUND_COUNT; i++) {
        unsigned age;
        o = fire_round(i, F(270), F(80), -20, i == O_PETAL ? -26 : 0);
        assert(o);
        for (age = 1; age <= 64; age++) {
            int16_t old_x = o->x;
            step_round(o);
            assert(o->x <= old_x);
            switch (i) {
            case O_FIN:
                if (age == 32) assert(o->y > F(96));
                if (age == 64) assert(o->y == F(80));
                break;
            case O_VOLT:
                if (age == 16) assert(o->y == F(60));
                if (age >= 32) assert(o->y == F(80));
                break;
            case O_SAW:
                if (age >= 35) assert(o->vx == -55);
                break;
            case O_PETAL:
                if (age >= 26) assert(!o->vy && o->y == F(80)-351);
                break;
            case O_CHIME:
                assert(old_x-o->x == (((age-1)&16) ? 30 : 10));
                break;
            case O_POLLEN:
                if (age <= 20) assert(!o->vy);
                if (age >= 52) assert(o->vy == 32);
                break;
            case O_ROCKET:
                if (age >= 24) assert(o->vx == -68 && o->y == F(80));
                break;
            case O_PRISM:
                assert(old_x-o->x == (age >= 16 && age <= 35 ? 0 : 20));
                break;
            }
        }
        o->live = O_EMPTY;
    }
}

static const uint32_t boss_scenes[] = {
    5099, 10799, 24899, 30099, 44699, 49799, 84749, 89899,
    104759, 5 * STAGE_SCENE + BELL_WARNING - 1, 125039, 129519, 144899, 149519, 164899, 169519
};

/* Check damage output only. The demo pilot can take unlimited hits.
 * Keep the ordinary starter loadout even when starting at a boss. */
static void starter_bosses(void)
{
    unsigned i;
    for (i = 0; i < sizeof(boss_scenes) / sizeof(boss_scenes[0]); i++) {
        unsigned before_fade = departures;
        g_time = 0;
        game_start(1, boss_scenes[i]);
        assert(g_reach == (i & 1));
        g_weapon = G_SKIP;
        memset(g_rank, 0, sizeof(g_rank));
        g_rank[G_SKIP] = 1;
        g_shield = g_pods = 0;
        while (g_time < 70 * 65 && !(g_boss && g_boss->dying)) {
            g_time++;
            game_step();
        }
        assert(g_boss && g_boss->dying && ACTIVE_RANK == 1 && !g_pods);
        printf("Boss %u, %u frames with the starter gun\n", i + 1, g_time);
        while (g_boss && g_time < 70 * 70) {
            g_time++;
            game_step();
        }
        assert(!g_boss);
        game_step();
        if (i & 1) {
            assert(g_part == P_CLEAR);
        } else {
            unsigned before = enters;
            uint16_t clock = g_clock;
            uint32_t score = g_score;
            uint8_t lives = g_lives;
            assert(g_part == P_CROSS && !g_reach);
            assert(departures == before_fade + 1);
            while (g_part == P_CROSS && g_time < 70 * 72) {
                assert(g_clock == clock && enters == before);
                g_time++;
                game_step();
            }
            assert(g_part == P_FLY && g_reach && enters == before + 1);
            assert(g_clock == clock + 1 && g_gift.live);
            assert(g_lives == lives && g_score == score && ACTIVE_RANK == 1);
            game_front(1);
            assert(!g_reach && enters == before + 2);
        }
    }
}

static void practice(void)
{
    unsigned stage, i;
    for (stage = 0; stage < STAGES; stage++) {
        uint32_t first = STAGE_SCENE * (stage + (stage >= 3));
        game_start(0, first);
        assert(game_scene() == first && g_stage == stage && !g_reach);
        assert(g_weapon == G_SKIP && ACTIVE_RANK == 1 && g_lives == 2);
        assert(!g_shield && !g_pods && !g_score);
        for (i = 1; i < WEAPONS; i++) assert(g_rank[i] == (stage != 0));
        for (i = 1; i < WAVES; i++) {
            assert(stages[stage].waves[i-1].at < stages[stage].waves[i].at);
        }
    }
    game_start(0, 5 * STAGE_SCENE + LIFT_START);
    assert(g_stage == 4 && g_reach && g_clock == LIFT_START);
    assert(g_weapon == G_SKIP && !g_shield && !g_pods && !g_score);
    for (i = 0; i < WEAPONS; i++) assert(g_rank[i] == 1);
}

static void extra_lives(void)
{
    uint8_t lives;
    game_start(0, 0);
    g_score = 24900;
    assert(g_lives == 2 && !g_one_up);
    kill_at(10);                         /* cross 2,500 between displayed scores */
    assert(g_score / 10 == 2505 && g_lives == 3 && g_one_up);
    assert(g_next_life == 75000UL);
    next_stage();
    assert(g_lives == 3 && g_score == 25050UL && g_next_life == 75000UL);
    g_score = 74500UL;
    game_gift(G_SHIELD, g_x, g_y);
    take_gift();                         /* land exactly on 7,500 */
    assert(g_lives == 4 && g_next_life == 125000UL && g_one_up);
    add_score(5000);
    assert(g_lives == 4);
    game_start(1, 0);                    /* attract mode spends no credits */
    lives = g_lives;
    g_score = 24900;
    kill_at(10);
    assert(g_lives == lives && !g_one_up && !g_continue_time);
}

static void speed_levels(void)
{
    unsigned level, stage, pass;
    int16_t dx = 0, dy = 0;
    game_start(0, 0);
    for (level = 1; level <= 5; level++) {
        int16_t previous_x = dx, previous_y = dy;
        assert(g_speed == level && g_weapon == G_SKIP && ACTIVE_RANK == 1);
        g_x = F(100);
        g_y = F(100);
        held = KEY_RIGHT;
        step_player();
        dx = g_x - F(100);
        held = KEY_LEFT;
        step_player();
        held = KEY_DOWN;
        step_player();
        dy = g_y - F(100);
        held = KEY_UP;
        step_player();
        held = 0;
        assert(g_x == F(100) && g_y == F(100));
        if (level == 1) assert(dx == 26 && dy == 23);
        assert(dx * 4 >= 5 * previous_x && dy * 4 >= 5 * previous_y);
        if (level == 5) assert(dx >= F(4) && dy >= F(4));
        /* Measure a diagonal through the actual input and pickup loop. */
        held = KEY_RIGHT;
        diagonal = KEY_UP;
        for (unsigned tick = 0; tick < 16; tick++) game_step();
        assert(g_x == F(100 + dx) && g_y == F(100 - dy));
        held = diagonal = 0;
        game_gift(G_SPEED, g_x, g_y);
        game_step();
    }
    assert(g_speed == 5 && g_label.name == G_BONUS);
    next_stage();
    assert(g_speed == 5);
    g_clock = 20 * 70 - 1;
    game_step();
    assert(!g_gift.live);                    /* no sixth level */

    for (stage = 0; stage < STAGES; stage++) {
        for (pass = 0; pass < 2; pass++) {
            uint16_t at = !pass ? 20 * 70 : 104 * 70;
            uint8_t slot;
            game_start(0, (stage + (stage >= 3)) * STAGE_SCENE + at - 1);
            g_x = F(76);
            g_y = pass ? F(106) : F(60);
            slot = g_next_gift;
            game_step();
            assert(g_speed == 1 && g_gift.live == G_SPEED + 1);
            assert(!within(g_gift.y, g_y, 48));
            assert(GIFT_AT(slot) - g_clock > 365);   /* time for it to leave */
            g_gift.x = g_x;
            g_time = pass ? 32 : 96;
            g_y = g_gift.y + F(gift_bob() + 15);
            game_step();
            assert(g_speed == 1 && g_gift.live);   /* number only */
            g_y = g_gift.y + F(gift_bob() + (pass ? 13 : -13));
            game_step();
            assert(g_speed == 2 && !g_gift.live && g_label.name == G_SPEED);
            assert(g_next_gift == slot);
        }
    }
    game_start(0, 20 * 70 - 1);
    game_gift(G_LANCE, F(230), F(60));
    game_step();
    assert(g_gift.live == G_LANCE + 1);
}

/* Even low hits must show the approach and skid before the wreck breaks up. */
static void finish_crash(void)
{
    uint8_t poses = 0, smoke = 0, impact = 0;
    unsigned i, frames = 0, burning = 0, shake = 0, skid = 0;
    uint16_t clock = g_clock, elapsed = g_part_time;
    int16_t x = g_x, y = g_y;
    assert(g_ship_lost && !g_continue_time);
    while (g_ship_lost && !g_continue_time) {
        assert(++frames < BURN_FRAMES + 75 + SKID_FRAMES + IMPACT_FRAMES);
        assert(g_clock == clock && g_part_time == elapsed);
        assert(g_x == x && g_y == y);
        if (!g_wreck.impact) poses |= 1U << g_wreck.pose;
        for (i = 0; i < BLASTS; i++) {
            if (!g_blasts[i].live) continue;
            if (g_blasts[i].first == SPR_SOOT) smoke++;
            if (g_blasts[i].first == SPR_IMPACT) {
                assert(g_blasts[i].y == F(IMPACT_Y) && g_wreck.impact);
                impact++;
            }
        }
        pressed = frames == 2 ? KEY_Z : 0;
        items = 0;
        memset(drawn, 0, sizeof(drawn));
        game_cover();
        game_draw();
        if (frames <= BURN_FRAMES) {
            int offset = hull_y - (g_wreck.y >> 4);
            assert(hull_y == fire_y && abs(offset) <= 2);
            if (frames <= 8 || frames == BURN_FRAMES) assert(!offset);
            if (frames == 9) assert(offset == -1);
            shake |= 1U << (offset + 2);
            assert(!g_wreck.impact && !g_wreck.pose && !g_wreck.wing);
            assert(drawn[SPR_WRECK] && drawn[SPR_FIRE_TRAIL + ((g_wreck.age >> 1) & 1)]);
            if (frames == 1 || frames == BURN_FRAMES - 13) assert(drawn[SPR_POP]);
            if (frames > 4) {
                for (i = 0; i < 5; i++) if (drawn[SPR_SOOT + i]) break;
                assert(i < 5);
            }
            burning++;
        }
        if (g_wreck.skid && !g_wreck.impact) {
            assert(g_wreck.y == F(LANDING_Y) && g_wreck.skid == ++skid);
            assert(drawn[SPR_SKID] + drawn[SPR_SKID + 1] == 1);
            assert(g_wreck.pose == 6 && drawn[SPR_FIRE_TRAIL + 2 + ((g_wreck.age >> 1) & 1)]);
        }
        game_step();
    }
    assert(burning == 42 && shake == 31);    /* centred, then +/-1 and +/-2 */
    assert(poses == 127 && g_wreck.wing && smoke && impact == 20 && skid == SKID_FRAMES);
}

static void crash_landings(void)
{
    unsigned i;
    /* Bill and nozzle are opposite ends of the same 21-pixel lever.
     * Keep the final correction to one pixel, still pitched down. */
    assert(exhaust[6][1] == exhaust[3][1] + 1 && exhaust[6][1] < 0);
    for (i = 4; i <= 6; i++) assert(exhaust[i][1] >= exhaust[i-1][1]);
    for (i = 0; i < 2; i++) {
        game_start(0, 0);
        g_speed = 4;
        g_x = i ? F(280) : F(LEFT);
        g_y = i ? F(154) : F(28);
        g_safe = 0;
        g_shield = 1;
        hit_player();
        assert(!g_ship_lost && g_lives == 2);
        g_safe = 0;
        hit_player();
        finish_crash();
        assert(g_lives == 1 && !g_ship_lost && g_speed == 4);
        assert(g_x < 0 && g_safe == SAFE_FRAMES);
    }

    /* Use the actual post-clamp motion, including stationary hits and
     * pilot input that runs into a playfield boundary. */
    for (i = 1; i <= MAX_SPEED; i++) {
        int x, y, h, v;
        for (x = LEFT; x <= 280; x += 61) {
            for (y = 28; y <= 154; y += 42) {
                for (h = -1; h <= 1; h++) for (v = -1; v <= 1; v++) {
                    int falling, min_y, early = 0, late = 0, touchdown = 0;
                    game_start(0, 0);
                    g_x = F(x);
                    g_y = F(y);
                    g_safe = 0;
                    g_speed = i;
                    held = h < 0 ? KEY_LEFT : h ? KEY_RIGHT : 0;
                    diagonal = v < 0 ? KEY_UP : v ? KEY_DOWN : 0;
                    step_player();
                    held = diagonal = 0;
                    min_y = g_y;
                    falling = g_y >= F(y);
                    hit_player();
                    while (!g_wreck.impact) {
                        int old_x = g_wreck.x, old_y = g_wreck.y;
                        unsigned pose = g_wreck.pose;
                        step_wreck();
                        assert(g_wreck.age <= BURN_FRAMES + 75 + SKID_FRAMES);
                        if (g_wreck.age <= BURN_FRAMES) {
                            assert(!g_wreck.pose && !g_wreck.impact && !g_wreck.wing);
                            if (!v || g_wreck.age >= 20) assert(g_wreck.y == old_y);
                            /* Compare eight-tick distances to smooth out subpixel rounding. */
                            if (g_wreck.age <= 8) early += g_wreck.x - old_x;
                            if (g_wreck.age > BURN_FRAMES - 8) late += g_wreck.x - old_x;
                        }
                        if (!g_wreck.skid) {
                            assert(g_wreck.pose >= pose && g_wreck.pose <= pose + 1);
                        } else {
                            if (!touchdown) {
                                assert(pose == 6 && g_wreck.pose == 6);
                                touchdown = g_wreck.x;
                            }
                            assert(g_wreck.pose == pose);   /* no pitch reversal at contact */
                        }
                        assert(g_wreck.pose < sizeof(exhaust) / sizeof(exhaust[0]));
                        assert(g_wreck.x >= old_x && g_wreck.x <= F(296));
                        if (falling) assert(g_wreck.y >= old_y);
                        if (g_wreck.y > old_y) falling = 1;
                        if (g_wreck.y < min_y) min_y = g_wreck.y;
                    }
                    assert(late > 0 && late < early);
                    assert(g_wreck.wing && min_y > g_y - F(9));
                    if (g_y >= F(y)) assert(min_y == g_y);
                    else assert(min_y < g_y);
                    assert(touchdown && g_wreck.x > touchdown && g_wreck.y == F(LANDING_Y));
                    assert(g_wreck.pose == 6 && g_wreck.skid == SKID_FRAMES);
                    if (x == LEFT && y == 28) assert(g_wreck.x > F(x + 95));
                    if (x == 280) assert(g_wreck.x > g_x + F(2));
                }
            }
        }
    }
}

static void lose_last_ship(void)
{
    g_safe = g_shield = g_lives = 0;
    hit_player();
    finish_crash();
    assert(g_continue_time == CONTINUE_FRAMES);
}

static void continues(void)
{
    unsigned i, n, loaded;
    uint16_t clock, elapsed;
    foe_t boss;
    static const int accept[] = { KEY_Z, KEY_CTRL, KEY_ENTER };

    game_start(0, 5099);
    for (i = 0; i < 250; i++) {
        g_time++;
        game_step();
    }
    assert(g_part == P_BOSS && g_boss && !g_boss->vx);
    g_boss->hp -= 5;
    boss = *g_boss;
    elapsed = g_part_time;
    clock = g_clock;
    loaded = enters;
    g_x = F(81) + 7;
    g_y = F(92) - 2;
    g_score = 24500;
    for (n = 0; n < 3; n++) {
        g_bombs = 0;
        g_weapon = G_LANCE;
        g_speed = MAX_SPEED;
        memset(g_rank, MAX_LEVEL, sizeof(g_rank));
        g_pods = 2;
        g_volley = g_reload = g_beam = 5;
        g_shots[0].kind = S_MISSILE;
        g_orbs[0].live = O_PINK;
        lose_last_ship();
        assert(!g_shots[0].kind && !g_beam);
        held = KEY_Z;
        for (i = 0; i < 90; i++) {
            items = 0;
            game_step();
            game_cover();
            game_draw();
        }
        assert(g_continue_time == CONTINUE_FRAMES - 90 && g_credits == 3 - n);
        held = 0;
        pressed = accept[n];
        game_step();
        pressed = 0;
        assert(!g_continue_time && g_credits == 2 - n && g_lives == 2);
        assert(g_bombs == 2);
        assert(g_part == P_BOSS && g_clock == clock && g_part_time == elapsed);
        assert(g_boss && !memcmp(g_boss, &boss, sizeof(boss)) && enters == loaded);
        assert(g_x == F(81) + 7 && g_y == F(92) - 2 && g_safe == SAFE_FRAMES);
        assert(g_weapon == G_SKIP && ACTIVE_RANK == 1 && !g_pods && !g_shield && g_speed == 1);
        for (i = 1; i < WEAPONS; i++) assert(!g_rank[i]);
        assert(!g_reload && !g_volley && !g_orbs[0].live);
        assert(g_score == 24500 && g_next_life == FIRST_LIFE);
        hit_player();
        assert(g_lives == 2);                /* protected on re-entry */
    }
    for (i = 0; i < 3; i++) {
        g_safe = 0;
        hit_player();
        finish_crash();
    }
    assert(!g_continue_time && !g_credits && g_part == P_OVER);

    game_start(0, 5 * STAGE_SCENE + LIFT_ASCENT - 1);
    assert(g_credits == 3 && g_reach && !g_score);
    lose_last_ship();
    for (i = 0; i < CONTINUE_FRAMES - 1; i++) game_step();
    assert(g_continue_time == 1 && g_clock == LIFT_ASCENT - 1);
    pressed = KEY_Z;
    game_step();
    pressed = 0;
    assert(!g_continue_time && g_clock == LIFT_ASCENT - 1 && g_credits == 2);
    assert(!g_boss_aid.wait);
    game_step();
    assert(g_clock == LIFT_ASCENT);
    next_stage();
    assert(g_credits == 2 && g_lives == 2);
    lose_last_ship();
    for (i = 0; i < CONTINUE_FRAMES; i++) game_step();
    assert(!g_continue_time && g_credits == 2 && g_part == P_OVER);
    game_start(0, 0);
    lose_last_ship();
    pressed = KEY_X;
    game_step();
    pressed = 0;
    assert(!g_continue_time && g_credits == 3 && g_part == P_OVER);
    game_start(0, 0);
    lose_last_ship();
    game_front(1);                          /* Esc to title */
    assert(!g_continue_time && g_part == P_FRONT);
}

static void boss_continues(void)
{
    unsigned i, tick;
    for (i = 0; i < sizeof(boss_scenes) / sizeof(boss_scenes[0]); i++) {
        game_start(0, boss_scenes[i]);
        for (tick = 0; tick < 600; tick++) {
            g_safe = 2;
            g_time++;
            game_step();
            assert(!g_gift.live);             /* no help on the first attempt */
        }
        assert(g_part == P_BOSS && g_boss && !g_boss->vx);
        lose_last_ship();
        pressed = KEY_ENTER;
        game_step();
        pressed = 0;
        assert(ACTIVE_RANK == 1 && !g_pods && !g_gift.live);
        for (tick = 1; tick <= 23 * 70; tick++) {
            uint8_t last = g_gift.live;
            g_safe = 2;                     /* simulate successful dodges */
            g_time++;
            game_step();
            if (tick == 4 * 70 || tick == 10 * 70 || tick == 16 * 70) {
                assert(!last && g_gift.aid);
                assert(g_gift.live == 1 + (tick == 10 * 70 ? G_POD : G_SKIP));
                assert(g_gift.x > g_x && abs(g_gift.y - g_y) == F(24));
                g_y = g_gift.y;             /* let the gem drift into the ship */
            } else assert(!g_gift.live || last);
        }
        assert(g_boss && !g_gift.live && !g_boss_aid.wait);
        assert(g_weapon == G_SKIP && ACTIVE_RANK == 3 && g_pods == 1);
        assert(g_speed == 1 && !g_shield && g_bombs == 2);
    }

    /* A busy slot defers the first drop. A miss costs one offer.
     * Another credit clears the old gem and starts a fresh delay. */
    game_start(0, 5099);
    game_step();
    assert(g_part == P_BOSS && !g_boss);
    lose_last_ship();
    pressed = KEY_Z;
    game_step();
    pressed = 0;
    for (tick = 0; tick < 250; tick++) {
        g_time++;
        game_step();
    }
    assert(g_boss_aid.wait > 3 * 70 && g_boss && !g_boss->vx);
    g_boss_aid.wait = 1;
    game_gift(G_FAN, F(230), F(80));
    game_step();
    assert(g_gift.live == G_FAN + 1 && !g_gift.aid && g_boss_aid.left == 3);
    g_gift.live = 0;
    game_step();
    assert(g_gift.live == G_SKIP + 1 && g_boss_aid.left == 2);
    for (tick = 0; tick < 6 * 70; tick++) {
        g_safe = 2;
        g_time++;
        game_step();
    }
    assert(ACTIVE_RANK == 1 && g_gift.live == G_SKIP + 1 && g_boss_aid.left == 1);
    lose_last_ship();
    pressed = KEY_CTRL;
    game_step();
    pressed = 0;
    assert(!g_gift.live && g_boss_aid.wait == 4 * 70 && g_boss_aid.left == 3);
    g_boss->hp = 1;
    hurt(g_boss, 1, g_boss->x, g_boss->y, HIT_TARGET);
    assert(g_boss->dying);
    g_boss_aid.wait = 1;
    for (tick = 0; tick < 151; tick++) {
        g_time++;
        game_step();
        assert(!g_gift.live);
    }
    assert(g_part == P_CROSS && !g_boss_aid.wait);
    for (tick = 0; tick < CROSS_FRAMES; tick++) game_step();
    assert(g_part == P_FLY && g_gift.live == G_POD + 1 && !g_gift.aid);
}

static void moving_lake(void)
{
    int16_t y;
    for (y = 122; y <= 174; y++) {
        orb_t *o;
        game_start(1, 104761);
        g_surface = y;
        g_x = F(40);
        shoot(S_SKIP, F(54), F(y - 4), 96, 48);
        step_shots();
        assert(g_shots[0].vy > 0 && g_shots[0].angle);
        step_shots();
        assert(g_shots[0].kind == S_SKIP && g_shots[0].vy < 0 && !g_shots[0].angle);
        o = fire_round(O_SKIMMER, F(174), F(y - 1), -35, 25);
        step_round(o);
        assert(o->vy < 0 && o->y < F(y));
        assert(mirror_y(y) == y - 6 && mirror_y(28) == y + 18);
        items = 0;
        game_draw();
    }
    g_surface = 148;
}

/* A ship near the boss has already seen the telegraph. It must still
 * dodge the shot, just as a ship on the far left must. */
static void close_volley(void)
{
    unsigned stage;
    for (stage = 0; stage < 2; stage++) {
        foe_t *f;
        game_start(0, stage ? 169519 : 149519);
        g_x = F(168);
        g_y = F(113);
        f = spawn(stage ? K_WARDEN : K_ENGINE, stage ? 115 : 114);
        f->vx = 0;
        for (f->age = 1; f->age <= 42; f->age++) step_late_boss(f, f->age);
        assert(g_orbs[0].live == (stage ? O_PINK : O_HARPOON));
        assert(g_orbs[0].y == g_y && g_orbs[0].x > g_x);
    }
}

/* Sample common firing positions with each gun at rank five and both pods.
 * The script cannot die, but the normal hit routine still sets g_safe.
 * No boss should die without forcing at least one move from the pilot. */
static void stationary_pilot(uint8_t weapon)
{
    unsigned stage, fight, i;
    for (stage = 4; stage < STAGES; stage++) {
        const wave_t *wave = stages[stage].waves;
        for (fight = 0; fight < 2; fight++, wave++) {
            unsigned wins = 0;
            while (!IS_BOSS(wave->kind)) wave++;
            for (i = 0; i < 9; i++) {
                unsigned hits = 0;
                game_start(1, (stage + 1) * STAGE_SCENE + wave->at - 1);
                g_pilot = BY_SCRIPT;
                g_script.x = F(48 + 60 * (i / 3));
                g_script.y = F((int)wave->y - 4 + 30 * ((int)(i % 3) - 1));
                g_script.fire = 1;
                g_weapon = weapon;
                ACTIVE_RANK = MAX_LEVEL;
                g_shield = 0;
                for (g_time = 0; g_time < 3000; g_time++) {
                    game_step();
                    if (g_safe == SAFE_FRAMES) hits++;
                    if (g_boss && g_boss->dying) {
                        assert(hits);
                        wins++;
                        break;
                    }
                }
            }
            assert(wins);
        }
    }
}

/* Even with the armour closed, each boss has a moving joint. Exercise
 * the ordinary and special phrase without having to collide with it. */
static void boss_motion(void)
{
    static const uint16_t joint[] = {
        SPR_CRAB_BACK, SPR_ANGLER_BACK, SPR_GLINT, SPR_GALLEON_FRONT,
        SPR_LADLE_BACK, SPR_FOUNDER_BACK, SPR_KOI_BACK, SPR_FOX_BACK
    };
    unsigned i, t;
    for (i = 0; i < sizeof(boss_scenes) / sizeof(boss_scenes[0]); i++) {
        uint16_t body = SPR_LATE_BOSS + (i & 1) * LATE_BOSS_STRIDE;
        uint16_t moving = i < 8 ? joint[i] : body + LATE_MOTION;
        unsigned changes = 0, last = 0;
        foe_t *f;
        game_start(1, boss_scenes[i]);
        f = spawn(K_CRAB + i, 80);
        assert(f);
        f->vx = 0;
        if (f->kind == K_PILOT) moving = body;
        if (f->kind == K_EEL) {
            for (t = 0; t < EEL_PATH; t++) g_path[t].y = F(80);
            g_time = 0;
        }
        for (t = 0; t < 320; t++) {
            unsigned k, state = 0;
            uint8_t phase = t % 160;
            f->age = t;
            g_special = f->kind == K_EEL ? (t < 36 ? 36-t : 0) : t >= 160;
            items = 0;
            memset(drawn, 0, sizeof(drawn));
            assert((boss_pose(f) == 2) == (phase >= 84 && phase <= 146));
            if (f->kind == K_EEL) draw_eel(f);
            else if (i < 8) draw_boss(f);
            else {
                late_boss_picture(f, put);
                if (f->kind == K_BELL) {
                    assert(drawn[body+LATE_MOTION+5] == (boss_pose(f) == 2));
                    if (t == 14 || t == 204) assert(drawn[body+LATE_MOTION]);
                }
                if (f->kind == K_PRESS && t == 42) assert(drawn[body+LATE_MOTION+5]);
                if (f->kind == K_WARDEN && phase == 42) assert(drawn[body+LATE_MOTION+5]);
            }
            if (f->kind == K_FOUNDER && (t == 85 || t == 203 || t == 219))
                assert(drawn[SPR_FOUNDER_FRONT+2]);
            if (t >= 70) continue;
            for (k = 0; k < (i < 8 || f->kind == K_PILOT ? 3 : 6); k++)
                if (drawn[moving+k]) state |= 1U << k;
            if (t && state != last) changes++;
            last = state;
        }
        assert(changes);
    }
    g_special = 0;
}

static void boss_feedback(void)
{
    unsigned i;
    for (i = 0; i < sizeof(boss_scenes) / sizeof(boss_scenes[0]); i++) {
        foe_t *f;
        uint16_t hp;
        game_start(1, boss_scenes[i]);
        f = spawn(K_CRAB + i, 80);
        assert(f && !g_strike.left);
        hp = f->hp;
        memset(sounds, 0, sizeof(sounds));
        if (f->kind != K_EEL) {
            hurt(f, 1, f->x, f->y, HIT_TARGET);
            assert(f->hp == hp && !g_strike.left && !sounds[FX_STRIKE]);
        }
        f->vx = 0;
        f->y = F(80);
        g_time = 0;
        shoot(S_BOLT, f->x - F(7), f->y, F(7), 0);
        step_shots();
        assert(f->hp < hp && g_strike.left == 6 && sounds[FX_STRIKE] == 1);
        assert(g_strike.x == f->x >> 4 && g_strike.y == 80);
        items = 0;
        memset(drawn, 0, sizeof(drawn));
        game_draw();
        assert(drawn[SPR_BURST] && drawn[SPR_GLINT + 2] && drawn[SPR_GLINT + 3]);
        /* The lance still damages the boss on a shared tick, without
         * mixing a second strike on top of the bolt. */
        g_beam = 3;
        g_y = F(76);
        hp = f->hp;
        step_beam();
        assert(f->hp < hp && sounds[FX_STRIKE] == 1);
    }
    game_start(1, 24899);
    spawn(K_EEL, 80);
    g_path[(g_path_at - EEL_STEP) & (EEL_PATH - 1)].x = F(140);
    g_path[(g_path_at - EEL_STEP) & (EEL_PATH - 1)].y = F(70);
    memset(sounds, 0, sizeof(sounds));
    shoot(S_BOLT, F(133), F(70), F(7), 0);
    step_shots();
    assert(sounds[FX_HIT] == 1 && !sounds[FX_STRIKE] && !g_strike.left);
}

/* Verify both alternating collision parities with real shots. Only a
 * ricochet that actually touched the water can ring the suspended bell
 * or charge the prism. An upward Fan pellet has no such privilege. */
static void bank_targets(void)
{
    unsigned stage, parity, i;
    for (stage = 0; stage < 2; stage++) {
        for (parity = 0; parity < 2; parity++) {
            foe_t *f;
            game_start(1, stage ? 169519 : 5 * STAGE_SCENE + BELL_WARNING - 1);
            g_time = parity;
            f = spawn(stage ? K_WARDEN : K_BELL, stage ? 115 : 69);
            f->vx = 0;
            f->age = 100;
            shoot(S_SKIP, f->x - F(5), f->y, 96, -48);
            step_shots();
            assert(!g_late.bank);
            memset(g_shots, 0, sizeof(g_shots));
            shoot(S_SKIP, stage ? F(90) : F(82), stage ? F(110) : F(114), 96, 48);
            for (i = 0; i < 26; i++) {
                g_time++;
                step_shots();
            }
            assert(g_late.bank && !g_shots[0].kind);
            assert(g_strike.left && g_strike.x == (f->x >> 4) + (stage ? PRISM_X : BELL_CLAPPER_X));
            assert(g_strike.y == (f->y >> 4) + (stage ? 0 : BELL_CLAPPER_Y));
            assert(g_score == (stage ? 0 : 500));
            step_late_boss(f, 1);
            assert(!g_late.bank && g_late.pulse);
            g_x = F(60);
            step_late_boss(f, stage ? 56 : 14);
            assert(g_orbs[0].live == (stage ? O_SKIMMER : O_EMPTY));
        }
    }
}

static void seal_and_train(void)
{
    unsigned i;
    foe_t *f;
    game_start(0, 120000);
    for (g_time = 0; g_time < 360; g_time++) game_step();
    assert(!g_late.seal && g_late.chain == 1 && g_score == 250);

    game_start(1, 129519);
    f = spawn(K_QUEEN, 83);
    f->vx = 0;
    f->age = 112;
    g_late.seal = 127;
    g_late.seal_y = F(82);
    fire_round(O_HARPOON, F(SEAL_X), F(38), -58, 0);
    step_dangers();
    assert(g_late.seal && g_orbs[0].live);
    fire_round(O_HARPOON, F(SEAL_X), F(82), -58, 0);
    step_dangers();
    assert(!g_late.seal && !g_orbs[1].live && g_late.reward == 105 && g_score == 250);

    game_start(1, 140000);
    for (i = 0; i < 3; i++) {
        f = spawn(K_CAR, 119);
        f->x = F(222);
        shoot(S_SKIP, F(82), F(114), 96, 48);
        for (g_time = 0; g_time < 27; g_time++) step_shots();
        assert(!f->kind && g_late.cars == i + 1);
    }
    assert(g_score == 3 * 150 + 1500);
    f = spawn(K_COUPLER, 110);
    step_late_boss(f, 1);
    assert(boss_pose(f) == 2);
}

static void uncoupling(void)
{
    foe_t *f;
    unsigned t;
    int16_t last[2];
    game_reel(2, 0);
    f = g_boss;
    f->vx = 0;
    f->age = 160;
    last[0] = last[1] = g_cars.dx[0];
    for (t = 1; t <= 160; t++) {
        unsigned k;
        f->age++;
        step_boss(f);
        for (k = 0; k < 2; k++) {
            int16_t x = f->x - g_cars.dx[k];
            int16_t y = f->y + F(k ? 10 : -38) + g_cars.dy[k];
            assert(abs(g_cars.dx[k] - last[k]) <= F(5));
            last[k] = g_cars.dx[k];
            assert(touched(x, y) == f && car_hit(f, F(50), y, 1));
        }
        if (t >= 44 && t <= 132) {
            assert(!touched(f->x - F(18), f->y - F(14)));
            assert(!car_hit(f, F(50), f->y - F(14), 1));
        }
    }
    assert(!g_special && !g_cars.dy[0] && !g_cars.dy[1]);
    assert(touched(f->x - F(18), f->y - F(4)) == f);
}

static void reels(void)
{
    unsigned shot, frame;
    enters = endings = 0;
    for (shot = 0; shot < 2 * DEMO_REELS; shot++) {
        game_reel(shot / 2, shot & 1);
        assert(g_boss && g_boss->kind == K_CANTOR + shot);
        assert(g_reach == (shot & 1));
        for (frame = 0; frame < 490; frame++) {
            g_time++;
            items = 0;
            game_step();
            game_cover();
            game_draw();
            assert(g_part == P_FRONT && !enters && !endings);
        }
    }
}

/* Never skip ahead in this run. Catch bad wave schedules, stale scene
 * state, late sprite ID errors and counter wrap across the entire route.
 * The demo pilot is invulnerable. This checks progression, not survival. */
static void campaign(void)
{
    unsigned long frame;
    unsigned bosses = 0, places = 0, specials = 0, ammunition = 0;
    uint8_t last = 0;
    enters = endings = 0;
    g_seed = 0xACE1;     /* match a cold start regardless of earlier tests */
    game_front(1);
    game_start(1, 0);
    g_time = 0;
    for (frame = 0; frame < 70UL * 60 * 45 && !endings; frame++) {
        g_time++;
        game_step();
        if (g_boss && !last) {
            assert(g_boss->kind == K_CRAB + bosses);
            bosses++;
        }
        last = game_boss();
        if (g_boss && g_special) specials |= 1U << (g_boss->kind - K_CRAB);
        if (g_stage < STAGES) {
            unsigned i;
            for (i = 0; i < ORBS; i++) {
                uint8_t kind = g_orbs[i].live;
                if (kind >= O_FIN) {
                    assert(kind == O_FIN + g_stage);
                    ammunition |= 1U << g_stage;
                }
            }
        }
        places |= 1U << (2*g_stage + g_reach);
        items = 0;
        game_cover();
        game_draw();
    }
    assert(endings == 1 && places == (1U << (2 * STAGES)) - 1);
    assert(bosses == 2 * STAGES && g_score > 0);
    assert(specials == (1U << bosses) - 1 && ammunition == (1U << STAGES) - 1);
    printf("Campaign completed in %lu frames, %u bosses\n", frame, bosses);
}

int main(void)
{
    uint8_t weapon;
    progression();
    pod_recovery();
    perfect_route();
    rank_caps();
    recovery();
    first_shield();
    bonus_burst();
    shaft_gift();
    cathedral_route();
    weapon_fire();
    rank_art();
    bombs();
    nova();
    projectiles();
    stage_rounds();
    starter_bosses();
    practice();
    extra_lives();
    speed_levels();
    crash_landings();
    continues();
    boss_continues();
    moving_lake();
    close_volley();
    for (weapon = 0; weapon < WEAPONS; weapon++) stationary_pilot(weapon);
    boss_motion();
    boss_feedback();
    bank_targets();
    seal_and_train();
    uncoupling();
    reels();
    campaign();
    puts("Skipstone checks passed");
    return 0;
}
