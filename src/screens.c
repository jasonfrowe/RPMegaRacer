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

static bool chosen(void) { return is_action_just_pressed(ACTION_FIRE) || is_action_just_pressed(ACTION_PAUSE); }
static bool up(void) { return is_action_just_pressed(ACTION_THRUST); }
static bool down(void) { return is_action_just_pressed(ACTION_REVERSE_THRUST); }
static bool left(void) { return is_action_just_pressed(ACTION_ROTATE_LEFT); }
static bool right(void) { return is_action_just_pressed(ACTION_ROTATE_RIGHT); }

static const char *const track_names[NUM_TRACKS] = {"MEGA OVAL", "DUST DEVIL", "DOCKSIDE", "FROSTBITE", "NEON CROSS", "CALDERA"};
static const char *const racer_names[NUM_CARS] = {"YOU", "BLUE BOLT", "GOLD RUSH", "VIPER"};
static const uint8_t racer_colours[NUM_CARS] = {C_RED, C_BLUE, C_YELLOW, C_GREEN};

/* ---- the title ---- */

static void title_pick(void)
{
    char buf[] = "< 1  TRACK       >";
    text_fill(8, 21, 24, 1, ' ', ON(C_NAVY, C_CYAN));
    if (saved.reached < 2) {
        text_center(21, "WIN TO OPEN THE NEXT TRACK", ON(C_NAVY, C_GREY));
        return;
    }
    buf[2] = (char)('0' + title_track);
    memcpy(buf + 5, "           ", 11);
    memcpy(buf + 5, track_names[title_track - 1], strlen(track_names[title_track - 1]));
    text_center(21, buf, ON(C_NAVY, C_CYAN));
}

void title_start(void)
{
    frames = 0;
    text_clear();
    text_fill(6, 18, 28, 5, ' ', ON(C_NAVY, C_WHITE));
    title_pick();
    text_fill(0, 28, TXT_COLS, 2, ' ', BAR);
    text_center(28, "STEER  A GAS  B BRAKE  X DRS  Y RESCUE", ON(C_NAVY, C_SILVER));
    text_center(29, "GRAB WRENCHES - WIN RACES - TUNE UP", ON(C_NAVY, C_YELLOW));
}

bool title_frame(void)
{
    rng_u8(); /* so that when START is pressed makes a difference */
    frames++;
    text_center(19, (frames & 32) ? "PRESS START" : "           ", ON(C_NAVY, C_WHITE));
    if (saved.reached > 1 && (left() || right())) {
        if (right())
            title_track = title_track >= saved.reached ? 1 : title_track + 1;
        else
            title_track = title_track <= 1 ? saved.reached : title_track - 1;
        title_pick();
        sfx_quiet = false;
        sfx_play(SFX_MOVE, SFX_PRI_LOW);
        sfx_quiet = true;
    }
    return chosen();
}

/* ---- results ---- */

static uint8_t prize, bonus;

void results_start(void)
{
    static const uint8_t points[4] = {100, 50, 25, 10}, spanners[4] = {4, 2, 1, 1};
    const Racer *p = &racers[PLAYER];
    frames = 0;
    prize = spanners[p->place - 1];
    bonus = 0;
    career_points(points[p->place - 1]);
    career.wrenches = career.wrenches + prize > 99 ? 99 : career.wrenches + prize;
    if (p->best && (!saved.best_lap[current_track - 1] || p->best < saved.best_lap[current_track - 1])) {
        saved.best_lap[current_track - 1] = p->best;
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
    const Racer *p = &racers[PLAYER];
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
        text(8, 16, "BEST LAP", ON(C_NAVY, C_SILVER));
        put_time(buf, p->best);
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
        text_center(22, (frames & 16) ? "PRESS START" : "           ", ON(C_NAVY, C_WHITE));
}

/* ---- the garage ---- */

static const char *const up_names[UP_COUNT] = {"ENGINE", "GEARBOX", "TYRES", "TURBO"};
static const char *const up_notes[UP_COUNT + 1] = {
    "MORE TOP SPEED", "QUICKER OUT OF THE CORNERS", "MORE GRIP, SHORTER SKIDS", "LONGER, STRONGER DRS", "ON TO THE GRID"};

static void shop_draw(void)
{
    char buf[8];
    buf[0] = 'x';
    put_num(buf + 1, career.wrenches, 2, '0');
    text(31, 5, buf, ON(C_NAVY, C_YELLOW));
    for (uint8_t i = 0; i <= UP_COUNT; i++) {
        uint8_t y = 8 + i * 2, bg = i == cursor ? C_BLUE : C_NAVY;
        text_fill(5, y, 30, 1, ' ', ON(bg, C_WHITE));
        text(5, y, i == cursor ? "\x10" : " ", ON(bg, C_YELLOW));
        if (i == UP_COUNT) {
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
    text_fill(4, 19, 32, 1, ' ', ON(C_NAVY, C_WHITE));
    text_center(19, up_notes[cursor], ON(C_NAVY, C_SILVER));
}

void shop_start(void)
{
    frames = 0;
    cursor = career.wrenches >= 2 ? 0 : UP_COUNT;
    sprites_hide();
    text_clear();
    text_box(2, 2, 36, 25);
    text(5, 5, "THE GARAGE", ON(C_NAVY, C_CYAN));
    text(5, 22, "NEXT:", ON(C_NAVY, C_GREY));
    text(11, 22, track_names[current_track - 1], ON(C_NAVY, C_WHITE));
    text(5, 24, "BEST LAP", ON(C_NAVY, C_GREY));
    char buf[12];
    if (saved.best_lap[current_track - 1])
        put_time(buf, saved.best_lap[current_track - 1]);
    else
        memcpy(buf, "NONE YET", 9);
    text(14, 24, buf, ON(C_NAVY, C_WHITE));
    text(25, 24, "CREDITS", ON(C_NAVY, C_GREY));
    put_num(buf, career.credits, 1, ' ');
    text(33, 24, buf, ON(C_NAVY, C_RED));
    shop_draw();
    top_at(TOP_ICON, 230, 36, IMG_WRENCH);
    gfx_view(VIEW_TEXT);
}

bool shop_frame(void)
{
    frames++;
    if (up() || down()) {
        cursor = down() ? (cursor == UP_COUNT ? 0 : cursor + 1) : (cursor ? cursor - 1 : UP_COUNT);
        sfx_play(SFX_MOVE, SFX_PRI_LOW);
        shop_draw();
    }
    if (chosen() && frames > 10) {
        if (cursor == UP_COUNT)
            return true;
        sfx_play(upgrade_buy(cursor) ? SFX_BUY : SFX_DENY, SFX_PRI_EVENT);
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
    put_num(buf, career.score, 5, ' ');
    memcpy(buf + 5, "0", 2);
    text(23, 11, buf, ON(C_NAVY, C_YELLOW));
    text(10, 12, "RACES WON", ON(C_NAVY, C_GREY));
    put_num(buf, career.races, 3, ' ');
    text(26, 12, buf, ON(C_NAVY, C_WHITE));
    if (place < SCORES)
        text_center(15, "A HIGH SCORE!  YOUR INITIALS:", ON(C_NAVY, C_CYAN));
    gfx_view(VIEW_TEXT);
}

bool over_frame(void)
{
    frames++;
    if (place >= SCORES) {
        if (frames > 60)
            text_center(18, (frames & 16) ? "PRESS START" : "           ", ON(C_NAVY, C_WHITE));
        return frames > 60 && chosen();
    }
    if (up() || right())
        initials[cursor] = initials[cursor] == 'Z' ? 'A' : initials[cursor] + 1;
    if (down() || left())
        initials[cursor] = initials[cursor] == 'A' ? 'Z' : initials[cursor] - 1;
    if (is_action_just_pressed(ACTION_SUPER_FIRE) && cursor)
        cursor--;
    for (uint8_t i = 0; i < NAME_LEN; i++)
        text_fill(17 + i * 2, 18, 1, 1, (uint8_t)initials[i], i == cursor && (frames & 16) ? ON(C_BLUE, C_WHITE) : ON(C_NAVY, C_YELLOW));
    if (frames > 20 && chosen()) {
        sfx_play(SFX_MOVE, SFX_PRI_LOW);
        if (++cursor == NAME_LEN) {
            score_insert(place, initials);
            save_store();
            return true;
        }
    }
    return false;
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
        put_num(buf, saved.scores[i].score, 5, ' ');
        memcpy(buf + 5, "0", 2);
        text(18, y, buf, c);
        put_num(buf, saved.scores[i].races, 2, ' ');
        memcpy(buf + 2, " WON", 5);
        text(26, y, buf, ON(C_NAVY, C_GREY));
    }
    text_center(15, "TRACK RECORDS", ON(C_NAVY, C_CYAN));
    for (uint8_t i = 0; i < NUM_TRACKS; i++) {
        text(8, 17 + i, track_names[i], ON(C_NAVY, C_SILVER));
        if (saved.best_lap[i])
            put_time(buf, saved.best_lap[i]);
        else
            memcpy(buf, "-:--.--", 8);
        text(25, 17 + i, buf, ON(C_NAVY, C_WHITE));
    }
    gfx_view(VIEW_TEXT);
}

bool scores_frame(void)
{
    return (++frames > 20 && chosen()) || frames > 600;
}
