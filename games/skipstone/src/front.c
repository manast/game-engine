/* Skipstone: what an arcade machine shows while nobody plays, a loop of the
 * title, the way to play, a demo and the high scores, and the screens before
 * and after a game. The scenery never stops behind them. */

#include <dos.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <retro/keyboard.h>
#include "skip.h"

#define SCORE_FILE "SKIP.HI"
#define MAGIC      0x4953
#define LINES      7
#define LETTERS    3
#define NIGHT      2                    /* the dark light behind the table */

enum { GAME, TITLE, TEACH, DEMO, SCORES, NAME, HOME };

typedef struct { char name[LETTERS + 1]; uint32_t score; } line_t;

static struct { uint16_t magic; line_t lines[LINES]; uint16_t sum; } g_table = {
    MAGIC, {
        { "SKP", 50000 }, { "ORB", 40000 }, { "JET", 30000 }, { "GEM", 20000 },
        { "POD", 15000 }, { "RAY", 10000 }, { "KOI", 5000 }
    }, 0
};

static uint8_t g_screen;
static uint32_t g_final_score;
static uint16_t g_since;                /* frames that it has been up */
static uint8_t g_line = LINES;          /* the player's place in the table */
static uint8_t g_letter;                /* being chosen */
static uint8_t g_held;                  /* frames that up or down is down */
static uint8_t g_demos;
static uint8_t g_reel;                  /* one-based, zero for full play */
#define REEL_HALF 490                   /* seven seconds, 61 pixels of pan */
static uint8_t g_practice;             /* a direct start does not rank */

/*--- texts ----------------------------------------------------------------*/

static int16_t letter(char c, uint16_t *sprite)
{
    static const char others[] = ".-!:>";

    if (c == ' ') return 4;
    if (c >= '0' && c <= '9') {
        *sprite = SPR_DIGIT + c - '0';
        return 7;
    }
    c = c >= 'A' ? c - 'A' : 26 + (strchr(others, c) - others);
    *sprite = SPR_SMALL + c;
    return art_small_widths[c];
}

int16_t put_string(const char *text, int16_t x, int16_t y, uint8_t middle)
{
    const char *c;
    uint16_t sprite = 0;

    if (middle) {
        int16_t width = 0;
        for (c = text; *c; c++) width += letter(*c, &sprite);
        x -= width >> 1;
    }
    for (c = text; *c; c++) {
        int16_t width = letter(*c, &sprite);
        if (*c != ' ') put(sprite, x, sprite < SPR_SMALL ? y - 4 : y);
        x += width;
    }
    return x;
}

void put_number(uint32_t number, int16_t right, int16_t y)
{
    uint8_t i;

    for (i = 0; i < 6 && (number || !i); i++, number /= 10) {
        put(SPR_DIGIT + (uint8_t)(number % 10), right - i * 8, y);
    }
}

/*--- the table of high scores ---------------------------------------------*/

static uint16_t sum(void)
{
    const uint8_t *b = (const uint8_t *)g_table.lines;
    uint16_t i, n = 0x5A;

    for (i = 0; i < sizeof(g_table.lines); i++) n = n * 31 + b[i];
    return n;
}

/* A file that is missing or damaged leaves the table as it is. */
static void load_scores(void)
{
    static uint8_t ours[sizeof(g_table)];
    unsigned got = 0;
    int file;

    memcpy(ours, &g_table, sizeof(g_table));
    if (_dos_open(SCORE_FILE, O_RDONLY, &file)) return;
    _dos_read(file, &g_table, sizeof(g_table), &got);
    _dos_close(file);
    if (got != sizeof(g_table) || g_table.magic != MAGIC ||
        g_table.sum != sum()) memcpy(&g_table, ours, sizeof(g_table));
}

/* The disk takes longer than a frame, so the screen is black meanwhile. */
static void save_scores(void)
{
    unsigned done;
    int file;

    g_table.sum = sum();
    blackout(NIGHT, 1);
    if (_dos_creat(SCORE_FILE, _A_NORMAL, &file)) return;
    _dos_write(file, &g_table, sizeof(g_table), &done);
    _dos_close(file);
}

/*--- screens --------------------------------------------------------------*/

static void show(uint8_t screen)
{
    static const uint32_t demos[] = { 0, 24600UL, 42600UL, 82800UL };
    uint8_t before = g_screen;

    g_screen = screen;
    g_since = 0;
    g_reel = 0;
    if (screen == DEMO) {
        uint8_t index = g_demos;
        g_demos = (index + 1) % (DEMO_REELS + sizeof(demos) / sizeof(demos[0]));
        if (index < DEMO_REELS) {
            g_reel = index + 1;
            reel_enter(index, 0);
        } else {
            game_start(1, demos[index - DEMO_REELS]);
        }
        return;
    }
    game_front(screen < SCORES);
    g_script.x = F(110);
    g_script.y = F(104);
    g_script.fire = 0;
    if (screen >= SCORES) g_script.x = F(380);
    if (screen == NAME) music(TUNE_WIN);
    else if (before == DEMO || before == GAME || before == HOME) music(TUNE_TITLE);
    blackout(screen == TITLE ? 0 : screen == TEACH ? 1 : NIGHT,
             screen >= SCORES);
}

void front_start(uint8_t demo)
{
    load_scores();
    if (demo == ENDING_SCENE - FRONT_SCENE) {
        game_start(1, LAST_SCENE);
        music(TUNE_WIN);
        front_victory(0);
        return;
    }
    /* The title track is already running under the opening picture. */
    g_screen = TITLE;
    if (demo) g_demos = demo - 1;
    show(demo ? DEMO : TITLE);
}

uint8_t front_game(void)
{
    return g_screen == GAME;
}

void front_victory(uint32_t score)
{
    g_screen = HOME;
    g_since = 0;
    g_final_score = score;
}

void front_over(uint32_t score)
{
    line_t *l = g_table.lines;

    if (g_practice) {
        show(SCORES);
        return;
    }
    for (g_line = 0; g_line < LINES && l[g_line].score >= score; g_line++) {}
    if (g_line == LINES) {
        show(SCORES);
        return;
    }
    memmove(l + g_line + 1, l + g_line,
            (LINES - 1 - g_line) * sizeof(*l));
    strcpy(l[g_line].name, "A--");
    l[g_line].score = score;
    g_letter = 0;
    show(NAME);
}

static uint8_t fire_pressed(void)
{
    return retro_key_pressed(KEY_Z) || retro_key_pressed(KEY_CTRL) ||
           retro_key_pressed(KEY_SPACE) || retro_key_pressed(KEY_ENTER);
}

static void step_name(void)
{
    char *c = &g_table.lines[g_line].name[g_letter];
    int8_t turn = (int8_t)(!!retro_key_down(KEY_UP) - !!retro_key_down(KEY_DOWN));

    if (g_since < 30) return;           /* fire may still be down */
    if (!turn) {
        g_held = 0;
    } else if (++g_held == 1 || g_held == 26) {
        if (g_held > 1) g_held = 18;    /* repeats every 8 frames */
        *c += turn;
        if (*c > 'Z') *c = 'A';
        if (*c < 'A') *c = 'Z';
        effect(FX_SHOT);
    }
    if (retro_key_pressed(KEY_LEFT) && g_letter) {
        *c = '-';
        g_letter--;
    } else if (fire_pressed() || retro_key_pressed(KEY_RIGHT)) {
        effect(FX_PICKUP);
        if (++g_letter < LETTERS) c[1] = c[0];
    }
    if (g_letter == LETTERS || g_since > 70 * 45) {
        save_scores();
        show(SCORES);
    }
}

/* The way to play: the ship does what the text says. */
static void step_teach(void)
{
    static const struct { uint16_t at; uint8_t what, y; } events[] = {
        { 290, 1, 100 }, { 340, 1, 100 }, { 580, 1, 118 }, { 630, 1, 118 },
        { 680, 1, 118 }, { 900, 0, G_FAN }, { 910, 3, 96 }, { 934, 3, 96 },
        { 1040, 0, G_LANCE }, { 1050, 3, 100 }, { 1074, 3, 100 },
        { 1180, 0, G_HOMING }, { 1190, 3, 80 }, { 1214, 3, 80 },
        { 1360, 20 + G_SHIELD, 90 }, { 1500, 20 + G_POD, 120 },
        { 1640, 20 + G_SPEED, 96 }
    };
    uint8_t i;

    if (g_since > 60 && g_since < 290) {
        g_script.x = F(110) + SIN((g_since - 60) * 2) * 9;
        g_script.y = F(110) - SIN((g_since - 60) * 2 + 64) * 5 + 5 * 127;
        g_script.y -= F(24);
    } else {
        g_script.x = F(80);
        g_script.y = F(96);
    }
    if (g_since >= 1360) g_script.y = game_gift_y(F(96));
    g_script.fire = g_since > 330 && g_since < 1360;
    for (i = 0; i < sizeof(events) / sizeof(events[0]); i++) {
        if (g_since != events[i].at) continue;
        if (!events[i].what) game_weapon(events[i].y);
        else if (events[i].what >= 20) {
            game_gift(events[i].what - 20, F(230), F(events[i].y));
        } else game_enemy(events[i].what, events[i].y);
    }
}

/* Goes on by one frame. Returns 0 to end the program. */
uint8_t front_step(void)
{
    uint8_t key;
    uint32_t practice = 0;
    static const uint16_t lengths[] = { 0, 640, 1800, 2000, 640, 0 };

    g_since++;
    if (g_screen == HOME) {
        /* Only a fresh press skips the fly-past. Leave the score intact. */
        if (g_since >= 70 * 14 || retro_key_pressed(KEY_ESC) ||
            (g_since > 70 && fire_pressed())) {
            front_over(g_final_score);
            return FRONT_PLAY;
        }
        ending_draw(g_since, g_final_score);
        return FRONT_ENDING;
    }
    if (retro_key_pressed(KEY_ESC)) {
        if (g_screen != GAME && g_screen != NAME && g_screen != DEMO) return 0;
        if (g_screen == NAME) save_scores();
        show(TITLE);
        return 1;
    }
    if (g_screen == GAME) return 1;
    if (g_screen == NAME) {
        step_name();
        return 1;
    }
    if (g_screen == TITLE) {
        if (retro_key_pressed(KEY_D)) {
            g_demos %= DEMO_REELS;
            show(DEMO);
            return FRONT_REEL;
        }
        for (key = KEY_2; key <= KEY_8; key++) {
            if (retro_key_pressed(key))
                practice = (key - KEY_2 + 1 + (key >= KEY_4)) * STAGE_SCENE;
        }
        if (retro_key_pressed(KEY_V)) practice = 5 * STAGE_SCENE + LIFT_START;
    }
    if (fire_pressed() || practice) {
        g_reel = 0;
        g_practice = practice != 0;
        g_screen = GAME;
        g_line = LINES;
        game_start(0, practice);
        return 1;
    }
    if (g_reel && g_since == REEL_HALF) reel_enter(g_reel - 1, 1);
    if (g_since >= (g_reel ? 2 * REEL_HALF : lengths[g_screen])) {
        show(g_screen == SCORES ? TITLE : g_screen + 1);
    }
    if (g_reel) return FRONT_REEL;
    if (g_screen == TITLE) {
        g_script.fire = g_since > 150 && (g_since & 127) < 60;
        g_script.y = F(100) + SIN(g_since) * 2;
    } else if (g_screen == TEACH) {
        step_teach();
    }
    return 1;
}

/*--- drawing --------------------------------------------------------------*/

static void draw_teach(void)
{
    static const struct { uint16_t until; const char *text; } parts[] = {
        { 290, "FLY" }, { 560, "FIRE" }, { 880, "SHOTS SKIP OFF THE LAKE" },
        { 1340, "NEXT WEAPON" }, { 1800, "GEMS ARM AND UPGRADE" }
    };
    uint8_t i = 0;

    put_text(TEXT_HOW_TO_PLAY, 160, 18);
    if (g_since < 40) return;
    if (g_since >= 1420 && g_since < 1590) {
        put(SPR_BOMB_ICON, 81, 48);
        put_string("C  THROW A BOMB", 160, 48, 1);
        return;
    }
    if (g_since >= 1590) {
        put_string("1UP AT 2500 THEN EVERY 5000", 160, 48, 1);
        return;
    }
    while (i < 4 && g_since >= parts[i].until) i++;
    if (i == 2 || i == 4) {
        put_string(parts[i].text, 160, 48, 1);
        return;
    }
    put(i == 0 ? SPR_KEYS + 2 : i == 1 ? SPR_KEYS : SPR_KEYS + 1,
        i == 3 ? 122 : 140, 48);
    put_string(parts[i].text, i == 0 ? 164 : i == 1 ? 154 : 136, 48, 0);
}

static void draw_table(void)
{
    uint8_t i;

    put_text(g_screen == NAME ? TEXT_NEW_HIGH_SCORE : TEXT_HIGH_SCORES, 160, 18);
    for (i = 0; i < LINES; i++) {
        const line_t *l = &g_table.lines[i];
        int16_t y = 44 + i * 16;
        int16_t x = 0;
        uint8_t k;
        char one[2] = { 0, 0 };
        if (g_screen == SCORES) {       /* they slide in one after the other */
            int16_t left = (int16_t)(i * 10 + 40) - (int16_t)g_since;
            if (left > 40) break;
            if (left > 0) x = left * 8;
        }
        if (i == g_line) {
            if (g_since & 8 && g_screen == SCORES) continue;
            put_string(">", 92, y, 0);
        }
        one[0] = '1' + i;
        put_string(one, 106 + x, y, 0);
        for (k = 0; k < LETTERS; k++) {
            if (g_screen == NAME && i == g_line && k == g_letter &&
                g_since & 8) continue;
            one[0] = l->name[k];
            put_string(one, 130 + k * 9 + x, y, 0);
        }
        put_number(l->score / 10, 206 + x, y - 4);
    }
    if (g_screen == NAME) {
        put(SPR_KEYS + 2, 82, 187);
        put_string("LETTER", 104, 187, 0);
        put(SPR_KEYS, 172, 187);
        put_string("NEXT", 184, 187, 0);
    }
}

void front_draw(void)
{
    switch (g_screen) {
    case HOME:
        break;
    case GAME:
        if (game_scene() > 150 && game_scene() < 520) {      /* a reminder */
            int16_t x;
            put(SPR_KEYS + 2, 48, 18);
            x = put_string("FLY", 68, 18, 0);
            put(SPR_KEYS, x + 20, 18);
            x = put_string("FIRE", x + 31, 18, 0);
            put(SPR_KEYS + 1, x + 20, 18);
            x = put_string("WEAPON", x + 31, 18, 0);
            put_string("C BOMB", x + 12, 18, 0);
        }
        break;
    case TITLE:
        put(SPR_LOGO, 160, g_since < 50 ? (int16_t)g_since * 2 - 50 : 50);
        if (g_since > 90 && g_since % 64 < 44) put_text(TEXT_PRESS_FIRE, 160, 150);
        if (g_since & 128) {
            put_string("2-8 PRACTICE    V LIFT    D DEMO", 160, 187, 1);
        } else {
            put_string("HIGH SCORE", 104, 187, 0);
            put_number(g_table.lines[0].score / 10, 206, 183);
        }
        break;
    case TEACH:
        draw_teach();
        break;
    case DEMO:
        if (g_reel) {
            static const char *const foes[] = {
                "THE CANTOR", "THE DROWNED BELL", "THE HARVESTER", "THE QUEEN",
                "THE COUPLER", "EXPRESS NO. 7", "THE OTHER PILOT", "THE WARDEN"
            };
            static const char *const hints[] = {
                "FIND THE QUIET LANE", "SKIP INTO THE CLAPPER",
                "CLIMB BEFORE THE STOMP", "BAIT THE STING INTO WAX",
                "FLY BETWEEN THE CARS", "WATCH THE PISTONS",
                "MOVE AFTER THE FLASH", "SKIP INTO THE PRISM"
            };
            uint8_t shot = (g_reel - 1) * 2 + (g_since >= REEL_HALF);
            put_string(foes[shot], 160, 10, 1);
            put_string(g_since & 128 ? "PRESS FIRE" : hints[shot], 160, 190, 1);
            break;
        }
        /* Only where nothing else is, and if there is time for it. */
        if (!g_full && !game_boss() && g_since & 32) {
            put_string(g_since & 64 ? "PRESS FIRE" : "DEMO", 212, 187, 1);
        }
        break;
    default:
        draw_table();
    }
}
