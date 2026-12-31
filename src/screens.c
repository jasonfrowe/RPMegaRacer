#include <rp6502.h>
#include <string.h>
#include "career.h"
#include "gfx.h"
#include "hud.h"
#include "input.h"
#include "music.h"
#include "race.h"
#include "rng.h"
#include "screens.h"
#include "sfx.h"
#include "track.h"

uint8_t title_track = 1;
static uint16_t frames;
static uint8_t cursor;

#define KEY static __attribute__((noinline)) bool
KEY up(void) { return is_action_just_pressed(ACTION_THRUST); }
KEY down(void) { return is_action_just_pressed(ACTION_REVERSE_THRUST); }
KEY left(void) { return is_action_just_pressed(ACTION_ROTATE_LEFT); }
KEY right(void) { return is_action_just_pressed(ACTION_ROTATE_RIGHT); }

static __attribute__((noinline)) void prompt(uint8_t y, bool on)
{
    text_center(y, on ? "PRESS A OR ENTER" : "                ", ON(C_NAVY, C_WHITE));
}

static const char *const track_names[NUM_TRACKS] = {"MEGA OVAL", "DUST DEVIL", "DOCKSIDE", "FROSTBITE", "NEON CROSS", "CALDERA"};
static const char *const racer_names[NUM_CARS] = {"YOU", "BLUE BOLT", "GOLD RUSH", "VIPER"};
static const uint8_t racer_colours[NUM_CARS] = {C_RED, C_BLUE, C_YELLOW, C_GREEN};

/* ---- the title ---- */

static const char *const level_names[3] = {"EASY", "NORMAL", "EXPERT"};
enum { PICK_TRACK, PICK_LEVEL, PICK_QUIT };
/* The title's rows. QUIT is there only if a launcher started us: without one, exit() stops a MiSTer, a Pocket,
 * RetroArch or a web page for good, and their own menus are the way out. */
static uint8_t picks;

static void title_row(uint8_t row, const char *s)
{
    uint8_t y = 20 + row, bg = cursor == row ? C_BLUE : C_NAVY;
    text_fill(7, y, 26, 1, ' ', ON(bg, C_WHITE));
    text(8, y, row == PICK_TRACK ? "TRACK" : row == PICK_LEVEL ? "LEVEL" : "QUIT", ON(bg, C_SILVER));
    text(16, y, s, ON(bg, C_WHITE));
    if (cursor == row && row != PICK_QUIT) {
        text(14, y, "\x11", ON(bg, C_YELLOW));
        text(31, y, "\x10", ON(bg, C_YELLOW));
    }
}

static void title_pick(void)
{
    title_row(PICK_TRACK, track_names[title_track - 1]);
    title_row(PICK_LEVEL, level_names[saved.level + 1]);
    if (picks > PICK_QUIT)
        title_row(PICK_QUIT, "");
}

void title_start(void)
{
    frames = 0;
    cursor = PICK_TRACK;
    picks = ria_attr_get(RIA_ATTR_LAUNCHER) > 0 ? PICK_QUIT + 1 : PICK_QUIT;
    text_clear();
    text_fill(6, 17, 28, 8, ' ', ON(C_NAVY, C_WHITE));
    title_pick();
    text_center(23, "X OR C: RECORDS", ON(C_NAVY, C_GREY));
    text_fill(0, 28, TXT_COLS, 2, ' ', BAR);
    text_center(28, "STEER  A GAS  B BRAKE  X DRS  Y RESCUE", ON(C_NAVY, C_SILVER));
    text_center(29, "GRAB WRENCHES - WIN RACES - TUNE UP", ON(C_NAVY, C_YELLOW));
}

uint8_t title_frame(void)
{
    rng_u8(); /* so that when A is pressed makes a difference */
    frames++;
    prompt(18, frames & 32);
    bool l = left(), r = right(), move = true;
    if (down())
        cursor = cursor == picks - 1 ? 0 : cursor + 1;
    else if (up())
        cursor = cursor ? cursor - 1 : picks - 1;
    else
        move = false;
    if (!move && cursor != PICK_QUIT && (l || r)) {
        if (cursor == PICK_LEVEL) {
            int8_t v = saved.level + (r ? 1 : -1); /* kept in the save when the race starts */
            saved.level = v > LEVEL_EXPERT ? LEVEL_EASY : v < LEVEL_EASY ? LEVEL_EXPERT : v;
        } else if (r) {
            title_track = title_track >= NUM_TRACKS ? 1 : title_track + 1;
        } else {
            title_track = title_track <= 1 ? NUM_TRACKS : title_track - 1;
        }
    }
    bool point = is_action_just_pressed(ACTION_BACK) && picks > PICK_QUIT;
    if (point) /* it only points there: nobody leaves by accident */
        cursor = PICK_QUIT;
    if (move || l || r || point) {
        title_pick();
        sfx_quiet = false;
        sfx_play(SFX_MOVE, SFX_PRI_LOW);
        sfx_quiet = true;
    }
    return !input_chosen() ? TITLE_STAY : cursor == PICK_QUIT ? TITLE_QUIT : TITLE_START;
}

/* ---- results ---- */

/* A track's quickest win */
static void put_record(char *buf, uint8_t i)
{
    if (saved.best_race[i])
        put_time(buf, saved.best_race[i]);
    else
        memcpy(buf, "-:--.--", 8);
}

static uint8_t prize, bonus;

void results_start(void)
{
    static const uint8_t points[4] = {100, 50, 25, 10}, spanners[4] = {4, 2, 1, 1};
    const Racer *p = &racers[PLAYER];
    frames = 0;
    prize = spanners[p->place - 1];
    bonus = 0;
    /* EASY pays half, EXPERT double. */
    uint8_t pay = points[p->place - 1];
    career_points(saved.level < 0 ? pay >> 1 : saved.level > 0 ? pay << 1 : pay);
    career.wrenches = career.wrenches + prize > 99 ? 99 : career.wrenches + prize;
    uint16_t *record = &saved.best_race[current_track - 1];
    if (p->place == 1 && (!*record || p->time < *record)) {
        *record = p->time;
        bonus = 50;
        career_points(bonus);
    }
    sprites_hide();
    text_clear();
    text_box(4, 5, 32, 19);
    text_center(7, trk.name, ON(C_NAVY, C_CYAN));
    text_center(9, p->place == 1 ? "*** YOU WIN! ***" : p->place == 2 ? "SECOND - SO CLOSE!" : p->place == 3 ? "THIRD PLACE" : "LAST PLACE",
                ON(C_NAVY, p->place == 1 ? C_GREEN : C_ORANGE));
    gfx_view(VIEW_TEXT);
}

void results_frame(void)
{
    char buf[24];
    frames++;
    if ((frames & 15) == 1) { /* the others are still coming in */
        for (uint8_t i = 0; i < NUM_CARS; i++) {
            const Racer *r = &racers[i];
            uint8_t y = 10 + r->place, c = ON(i == PLAYER ? C_PANEL : C_NAVY, racer_colours[i]);
            text_fill(7, y, 26, 1, ' ', c);
            put_num(buf, r->place, 1, ' ');
            text(8, y, buf, c);
            text(11, y, racer_names[i], c);
            if (r->finished)
                put_time(buf, r->time);
            else
                memcpy(buf, "RACING", 7);
            text(24, y, buf, c);
        }
    }
    if (frames == 20) {
        text(8, 16, "RECORD", ON(C_NAVY, C_SILVER));
        put_record(buf, current_track - 1);
        text(24, 16, buf, ON(C_NAVY, C_WHITE));
        if (bonus)
            text(8, 17, "TRACK RECORD!  +500", ON(C_NAVY, C_YELLOW));
    }
    if (frames == 40) {
        text(8, 19, "PRIZE", ON(C_NAVY, C_SILVER));
        for (uint8_t i = 0; i < prize; i++)
            top_at(TOP_ICON + i, 184 + i * 18, 148, IMG_WRENCH);
        sfx_play(SFX_WRENCH, SFX_PRI_EVENT);
    }
    if (frames > 90)
        prompt(22, frames & 16);
}

/* ---- the garage ---- */

static const char *const up_names[UP_COUNT] = {"ENGINE", "GEARBOX", "TYRES", "TURBO"};
enum { SHOP_CASH = UP_COUNT, SHOP_RACE, SHOP_ROWS };
static const char *const up_notes[SHOP_ROWS] = {
    "MORE TOP SPEED", "QUICKER STARTS AND EXITS", "TURN TIGHTER, SKID LESS", "LONGER, STRONGER DRS", "WRENCHES FOR POINTS", "ON TO THE GRID"};

static void shop_draw(void)
{
    char buf[12];
    buf[0] = 'x';
    put_num(buf + 1, career.wrenches, 2, '0');
    text(31, 5, buf, ON(C_NAVY, C_YELLOW));
    text(5, 6, "SCORE", ON(C_NAVY, C_GREY));
    text_score(11, 6, career.score, ON(C_NAVY, C_YELLOW));
    for (uint8_t i = 0; i < SHOP_ROWS; i++) {
        uint8_t y = 8 + i * 2, bg = i == cursor ? C_BLUE : C_NAVY;
        text_fill(5, y, 30, 1, ' ', ON(bg, C_WHITE));
        text(5, y, i == cursor ? "\x10" : " ", ON(bg, C_YELLOW));
        if (i == SHOP_CASH) {
            uint8_t n = cash_count();
            text(7, y, "CASH IN", ON(bg, n ? C_WHITE : C_GREY));
            if (n) {
                buf[0] = 'x';
                put_num(buf + 1, n, 2, '0');
                text(17, y, buf, ON(bg, C_YELLOW));
                put_num(buf, n * CASH_TENS, 4, ' ');
                memcpy(buf + 4, "0 PTS", 6);
                text(23, y, buf, ON(bg, C_GREEN));
            }
            continue;
        }
        if (i == SHOP_RACE) {
            text(7, y, "RACE!", ON(bg, C_GREEN));
            break;
        }
        text(7, y, up_names[i], ON(bg, C_WHITE));
        for (uint8_t k = 0; k < UP_MAX; k++)
            text_fill(17 + k * 2, y, 1, 1, 0xFE, ON(bg, k < career.up[i] ? C_GREEN : C_EDGE));
        uint8_t cost = upgrade_cost(i);
        if (cost) {
            put_num(buf, cost, 2, ' ');
            text(28, y, buf, ON(bg, cost <= career.wrenches ? C_YELLOW : C_RED));
        } else {
            text(28, y, "MAX", ON(bg, C_GREEN));
        }
    }
    text_fill(4, 20, 32, 1, ' ', ON(C_NAVY, C_WHITE));
    text_center(20, up_notes[cursor], ON(C_NAVY, C_SILVER));
}

void shop_show(void)
{
    sprites_hide();
    text_clear();
    text_box(2, 2, 36, 25);
    text(5, 4, "THE GARAGE", ON(C_NAVY, C_CYAN));
    text(5, 22, "NEXT:", ON(C_NAVY, C_GREY));
    text(11, 22, track_names[current_track - 1], ON(C_NAVY, C_WHITE));
    text(5, 24, "RECORD", ON(C_NAVY, C_GREY));
    char buf[12];
    put_record(buf, current_track - 1);
    text(14, 24, buf, ON(C_NAVY, C_WHITE));
    hud_hearts(33, 24);
    shop_draw();
    top_at(TOP_ICON, 230, 36, IMG_WRENCH);
    gfx_view(VIEW_TEXT);
}

void shop_start(void)
{
    frames = 0;
    cursor = !career.wrenches ? SHOP_RACE : upgrades_full() ? SHOP_CASH : career.wrenches >= 2 ? 0 : SHOP_RACE;
    shop_show();
}

bool shop_frame(void)
{
    frames++;
    if (up() || down()) {
        cursor = down() ? (cursor == SHOP_RACE ? 0 : cursor + 1) : (cursor ? cursor - 1 : SHOP_RACE);
        sfx_play(SFX_MOVE, SFX_PRI_LOW);
        shop_draw();
    }
    if (input_chosen() && frames > 10) {
        if (cursor == SHOP_RACE)
            return true;
        sfx_play((cursor == SHOP_CASH ? cash_in() : upgrade_buy(cursor)) ? SFX_BUY : SFX_DENY, SFX_PRI_EVENT);
        shop_draw();
    }
    return false;
}

/* ---- the end, and the table ---- */

static char initials[NAME_LEN + 1];
static uint8_t place;

void over_start(void)
{
    char buf[16];
    frames = 0;
    cursor = 0;
    memcpy(initials, "AAA", 4);
    place = score_place(career.score);
    sprites_hide();
    text_clear();
    text_box(5, 7, 30, 15);
    text_center(9, "GAME OVER", ON(C_NAVY, C_RED));
    text(10, 11, "SCORE", ON(C_NAVY, C_GREY));
    text_score(23, 11, career.score, ON(C_NAVY, C_YELLOW));
    text(10, 12, "RACES WON", ON(C_NAVY, C_GREY));
    put_num(buf, career.races, 3, ' ');
    text(26, 12, buf, ON(C_NAVY, C_WHITE));
    if (place < SCORES) {
        text_center(14, "A HIGH SCORE!", ON(C_NAVY, C_CYAN));
        text_center(16, "YOUR INITIALS:", ON(C_NAVY, C_CYAN));
    }
    gfx_view(VIEW_TEXT);
}

bool over_frame(void)
{
    frames++;
    if (place >= SCORES) {
        if (frames > 60)
            prompt(18, frames & 16);
        return frames > 60 && input_chosen();
    }
    if (up() || right())
        initials[cursor] = initials[cursor] == 'Z' ? 'A' : initials[cursor] + 1;
    if (down() || left())
        initials[cursor] = initials[cursor] == 'A' ? 'Z' : initials[cursor] - 1;
    if (is_action_just_pressed(ACTION_SUPER_FIRE) && cursor)
        cursor--;
    for (uint8_t i = 0; i < NAME_LEN; i++)
        text_fill(17 + i * 2, 18, 1, 1, (uint8_t)initials[i], i == cursor && (frames & 16) ? ON(C_BLUE, C_WHITE) : ON(C_NAVY, C_YELLOW));
    if (frames > 20 && input_chosen()) {
        sfx_play(SFX_MOVE, SFX_PRI_LOW);
        if (++cursor == NAME_LEN) {
            score_insert(place, initials);
            save_store();
            return true;
        }
    }
    return false;
}

static bool asking; /* whether to clear the records */

static void scores_foot(void)
{
    text_fill(4, 25, 32, 1, ' ', ON(C_NAVY, C_WHITE));
    if (asking)
        text_center(25, "CLEAR THEM?  UP: YES  GAS: NO", ON(C_NAVY, C_YELLOW));
    else if (any_record())
        text_center(25, "DRS: CLEAR TRACK RECORDS", ON(C_NAVY, C_GREY));
}

void scores_start(int8_t mark)
{
    char buf[12];
    frames = 0;
    sprites_hide();
    text_clear();
    text_box(3, 3, 34, 24);
    text_center(5, "BEST DRIVERS", ON(C_NAVY, C_CYAN));
    for (uint8_t i = 0; i < SCORES; i++) {
        uint8_t y = 7 + i, c = ON(C_NAVY, i == mark ? C_YELLOW : C_WHITE);
        put_num(buf, i + 1, 1, ' ');
        text(8, y, buf, c);
        text(12, y, saved.scores[i].name, c);
        text_score(18, y, saved.scores[i].score, c);
        put_num(buf, saved.scores[i].races, 2, ' ');
        memcpy(buf + 2, " WON", 5);
        text(26, y, buf, ON(C_NAVY, C_GREY));
    }
    text_center(15, "TRACK RECORDS", ON(C_NAVY, C_CYAN));
    for (uint8_t i = 0; i < NUM_TRACKS; i++) {
        text(8, 17 + i, track_names[i], ON(C_NAVY, C_SILVER));
        put_record(buf, i);
        text(25, 17 + i, buf, ON(C_NAVY, C_WHITE));
    }
    text_center(24, "B OR ESC: BACK", ON(C_NAVY, C_GREY));
    asking = false;
    scores_foot();
    gfx_view(VIEW_TEXT);
}

bool scores_frame(void)
{
    bool back = is_action_just_pressed(ACTION_BACK);
    if (asking) {
        bool yes = up();
        if (yes) {
            records_clear();
            save_store();
            sfx_play(SFX_BUY, SFX_PRI_EVENT);
            scores_start(-1);
        } else if (back || input_chosen()) {
            asking = false;
            frames = 0;
            scores_foot();
        }
        return false;
    }
    if (is_action_just_pressed(ACTION_ALT_FIRE) && any_record()) {
        asking = true;
        scores_foot();
        return false;
    }
    return back || (++frames > 20 && input_chosen()) || frames > 600;
}
