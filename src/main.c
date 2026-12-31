#include <rp6502.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "career.h"
#include "engine.h"
#include "gfx.h"
#include "hud.h"
#include "input.h"
#include "usb_hid_keys.h"
#include "items.h"
#include "log.h"
#include "music.h"
#include "race.h"
#include "rng.h"
#include "screens.h"
#include "sfx.h"
#include "track.h"

/* For the tests: frames the main loop missed, and frames run. */
uint16_t lag_frames;
uint16_t frame_count;
/* For the tests: poke a track number here on the title screen, to start there. */
volatile uint8_t debug_track;

uint16_t rng_x = 0xACE1;

/* Test mode, for the headless emulator:
 *   rp6502-emu RPMegaRacer.rp6502 --headless --phi2 0 -- race <track> [drs] [full] [easy|expert] [round]
 * full: the player's car has every upgrade. round: 1 is after six wins.
 * The AI drives every car through one race, the console gets each lap and
 * finish, and the program exits when the player's car is home. */
static bool test_mode;

/* Room for argv; llvm-mos skips the arguments without it. */
void *__argv_mem(size_t size)
{
    static char args[160];
    return size <= sizeof(args) ? args : NULL;
}

#define COUNTDOWN_FRAMES 240 /* 3, 2, 1 and GO a second each */

static uint8_t vs; /* the VSYNC last seen */

/* The loop starts afresh after a load, which takes many frames. */
static void after_load(void)
{
    vs = RIA.vsync;
}

/* ---- the title, over a race of its own ---- */

static uint8_t demo = 1;

static int8_t level_kept; /* as the save has it */

static void enter_title(void)
{
    engine_stop();
    career_start();
    sfx_quiet = true;
    autopilot = true;
    track_load(demo);
    title_load();
    demo = demo == NUM_TRACKS ? 1 : demo + 1;
    race_setup();
    watched = 1;
    sprites_hide();
    title_start();
    gfx_prepare();
    gfx_commit();
    gfx_view(VIEW_TITLE);
    music_play("ROM:Title.vgm");
    game_state = STATE_TITLE;
    state_timer = 0;
    after_load();
}

static void start_race(void)
{
    static const char *const songs[NUM_TRACKS] = {"ROM:Race1.vgm", "ROM:Race2.vgm", "ROM:Race3.vgm", "ROM:Race4.vgm", "ROM:Race5.vgm", "ROM:Race6.vgm"};
    sfx_quiet = false;
    autopilot = test_mode;
    watched = PLAYER;
    track_load(current_track);
    race_setup();
    sprites_hide();
    text_clear();
    gfx_prepare();
    gfx_commit();
    game_state = STATE_COUNTDOWN;
    hud_start();
    hud_message(trk.name, C_CYAN, 200);
    engine_start();
    music_play(songs[current_track - 1]);
    state_timer = COUNTDOWN_FRAMES;
    after_load();
}

static void title_step(void)
{
    if (debug_track) {
        title_track = debug_track;
        debug_track = 0;
        current_track = title_track;
        start_race();
        return;
    }
    race_step();
    uint8_t what = title_frame();
    if (what == TITLE_QUIT) { /* back to the launcher */
        music_stop();
        exit(0);
    }
    if (what == TITLE_START) {
        if (saved.level != level_kept) {
            save_store();
            level_kept = saved.level;
        }
        current_track = title_track;
        start_race();
        return;
    }
    if (++state_timer == 1500 || is_action_just_pressed(ACTION_ALT_FIRE)) {
        scores_start(-1);
        game_state = STATE_SCORES;
    }
}

/* ---- a race ---- */

static void engine_sound(void)
{
    const Racer *p = &racers[PLAYER];
    int16_t dx = 0, speed = 0;
    uint16_t best = 0xFFFF;
    for (uint8_t i = 1; i < NUM_CARS; i++) {
        const Car *c = &racers[i].car;
        int16_t x = PX(c->x) - PX(p->car.x), y = PX(c->y) - PX(p->car.y);
        uint16_t d = (uint16_t)(x < 0 ? -x : x) + (uint16_t)(y < 0 ? -y : y);
        if (d < best && !racers[i].out) {
            best = d;
            dx = x;
            speed = c->speed;
        }
    }
    engine_update(p->car.speed, p->car.gas, p->boost || p->drs_timer, p->out ? 0 : p->car.slide, dx, best, speed);
}

/* The small map, and a dot a car. */
static void map_draw(void)
{
    const int16_t left = 4, top = 188;
    top_at(TOP_MAP, left, top, 0);
    for (uint8_t i = 0; i < NUM_CARS; i++) {
        if (racers[i].out && (frame_count & 8))
            top_hide(TOP_DOT + NUM_CARS - 1 - i);
        else /* the player's last, on top */
            top_at(TOP_DOT + NUM_CARS - 1 - i, left - 2 + (PX(racers[i].car.x) >> 3), top - 2 + (PX(racers[i].car.y) >> 3), IMG_DOT + i * IMG_DOT_BYTES);
    }
    top_at(TOP_ICON, 208, -4, IMG_WRENCH);
}

/* Clear of the grid: under it where the cars start high on the screen, else over it. */
static void countdown_draw(void)
{
    static const uint16_t img[3] = {IMG_N1, IMG_N2, IMG_N3};
    static bool under;
    top_hide(TOP_COUNT);
    top_hide(TOP_GO);
    /* Which car is yours: under it, where every grid is clear. */
    if (state_timer)
        top_put(TOP_ICON + 1, PX(racers[PLAYER].car.x), PX(racers[PLAYER].car.y) + 18 + ((state_timer >> 3) & 1), IMG_YOU);
    else
        top_hide(TOP_ICON + 1);
    if (state_timer > 60) {
        under = PX(racers[PLAYER].car.y) + scroll_y < 108;
        uint8_t n = (uint8_t)((state_timer - 61) / 60), t = (uint8_t)((state_timer - 61) % 60);
        int16_t drop = t > 52 ? (t - 52) * 5 : 0;
        /* Each comes in from the edge, and stays */
        top_at(TOP_COUNT, 148, under ? 168 + drop : 36 - drop, img[n]);
    } else if (state_timer) {
        int16_t off = state_timer < 12 ? (12 - state_timer) * 6 : 0;
        top_at(TOP_GO, 136, under ? 168 + off : 36 - off, IMG_GO);
    }
}

static uint8_t pause_quit; /* the cursor: 0 on RESUME, 1 on TITLE SCREEN */

static void pause_items(void)
{
    static const char *const item[2] = {"RESUME", "TITLE SCREEN"};
    for (uint8_t i = 0; i < 2; i++) {
        uint8_t y = 15 + i * 2, bg = i == pause_quit ? C_BLUE : C_NAVY;
        text_fill(11, y, 18, 1, ' ', ON(bg, C_WHITE));
        text(12, y, i == pause_quit ? "\x10" : " ", ON(bg, C_YELLOW));
        text(14, y, item[i], ON(bg, C_WHITE));
    }
}

static void pause_toggle(void)
{
    paused = !paused;
    if (paused) {
        engine_stop();
        sprites_hide();
        text_fill(0, 2, TXT_COLS, TXT_ROWS - 2, ' ', C_NONE);
        text_box(10, 11, 20, 8);
        text_center(13, "PAUSED", ON(C_NAVY, C_CYAN));
        pause_quit = 0;
        pause_items();
        gfx_view(VIEW_TEXT);
    } else if (game_state == STATE_SHOP) {
        shop_show();
    } else {
        engine_start();
        hud_start();
    }
}

static void pause_frame(void)
{
    if (is_action_just_pressed(ACTION_THRUST) || is_action_just_pressed(ACTION_REVERSE_THRUST)) {
        pause_quit ^= 1;
        sfx_play(SFX_MOVE, SFX_PRI_LOW);
        pause_items();
    } else if (is_action_just_pressed(ACTION_BACK)) {
        pause_toggle();
    } else if (input_chosen()) {
        if (pause_quit) {
            paused = false;
            enter_title();
        } else {
            pause_toggle();
        }
    }
}

/* In a race, its countdown and the garage: whether the menu has this frame. */
static bool pausing(void)
{
    /* Start resumes, whatever is chosen; but on a menu Enter chooses */
    if (is_action_just_pressed(ACTION_PAUSE) && !((paused || game_state == STATE_SHOP) && key_pressed(KEY_ENTER))) {
        pause_toggle();
        return true;
    }
    if (paused) {
        pause_frame();
        return true;
    }
    return false;
}

static void countdown_step(void)
{
    if (pausing())
        return;
    if (state_timer == COUNTDOWN_FRAMES || state_timer == 180 || state_timer == 120)
        sfx_play(SFX_BEEP, SFX_PRI_EVENT);
    /* The revs can be heard, but nobody moves. */
    racers[PLAYER].car.gas = input_gas();
    if (--state_timer == 60) {
        game_state = STATE_RACING;
        sfx_play(SFX_GO, SFX_PRI_TOP);
    }
    hud_race();
    engine_sound();
}

static void show_results(void)
{
    results_start();
    game_state = STATE_FINISHED;
    state_timer = 90;
}

static void race_frame(void)
{
    if (pausing())
        return;

    race_step();
    hud_race();
    engine_sound();
    if (state_timer)
        state_timer--;

    if (racers[PLAYER].finished) {
        engine_stop();
        sfx_play(SFX_CHEER, SFX_PRI_TOP);
        music_play(racers[PLAYER].place == 1 ? "ROM:Podium.vgm" : "ROM:Over.vgm");
        game_state = STATE_FLAG;
        state_timer = 0;
        if (test_mode)
            show_results();
    }
}

/* The race goes on, and the AI drives the player's car, for as long as they like to watch. A press goes on to the results: a new
 * one, not the one they came home with. */
static void flag_frame(void)
{
    static const char *const place[NUM_CARS] = {"YOU WIN!", "SECOND PLACE", "THIRD PLACE", "FOURTH PLACE"};
    race_step();
    hud_race();
    uint8_t t = (uint8_t)state_timer;
    if (t == 0)
        hud_message(place[racers[PLAYER].place - 1], racers[PLAYER].place == 1 ? C_GREEN : C_YELLOW, 255);
    else if (t == 128)
        hud_message("PRESS A OR ENTER", C_WHITE, 255);
    if (state_timer++ >= 30 && input_chosen())
        show_results();
}

static void finished_frame(void)
{
    /* The race goes on behind the results; the AI drives the player home. */
    race_step();
    results_frame();
    if (state_timer) {
        state_timer--;
        return;
    }
    if (test_mode) {
        log_num("LAG ", lag_frames);
        log_num(" frames over ", frame_count);
        log_str("\n");
        exit(0);
    }
    if (!input_chosen())
        return;
    if (racers[PLAYER].place == 1) {
        career.races++;
        /* By wins, not by times past CALDERA: a career may start there. */
        career.round = career.races / ROUND_WINS;
        if (current_track == NUM_TRACKS) {
            current_track = 1;
            career_points(250);
        } else {
            current_track++;
        }
    } else if (career.credits) {
        career.credits--;
    } else {
        save_store();
        over_start();
        game_state = STATE_OVER;
        return;
    }
    save_store();
    shop_start();
    music_play("ROM:Garage.vgm");
    game_state = STATE_SHOP;
    after_load();
}

int main(int argc, char **argv)
{
    gfx_init();
    input_init();
    music_init();
    sfx_init();
    save_load();
    level_kept = saved.level;
    title_track = 1;

    if (argc >= 3 && strcmp(argv[1], "race") == 0) {
        test_mode = true;
        career_start();
        race_log = true;
        for (int i = 3; i < argc; i++) {
            if (argv[i][0] == 'd')
                autopilot_drs = true;
            else if (strcmp(argv[i], "easy") == 0)
                saved.level = LEVEL_EASY;
            else if (strcmp(argv[i], "expert") == 0)
                saved.level = LEVEL_EXPERT;
            else if (argv[i][0] == 'f')
                memset(career.up, UP_MAX, UP_COUNT);
            else
                career.round = (uint8_t)atoi(argv[i]);
        }
        current_track = (uint8_t)atoi(argv[2]);
        start_race();
    } else {
        enter_title();
    }

    after_load();
    while (1) {
        uint8_t now;
        while ((now = RIA.vsync) == vs)
            ;
        uint8_t passed = (uint8_t)(now - vs);
        if (passed > 1)
            lag_frames++;
        vs = now;
        frame_count++;

        gfx_commit();
        sfx_update();
        /* An eighth faster on the last lap. */
        if (game_state == STATE_RACING && !paused && racers[PLAYER].laps_done + 1 >= trk.laps && (frame_count & 7) == 0)
            passed++;
        music_update(passed);
        input_update();

        switch (game_state) {
        case STATE_TITLE:
            title_step();
            break;
        case STATE_COUNTDOWN:
            countdown_step();
            break;
        case STATE_RACING:
            race_frame();
            break;
        case STATE_FLAG:
            flag_frame();
            break;
        case STATE_FINISHED:
            finished_frame();
            break;
        case STATE_SHOP:
            if (!pausing() && shop_frame())
                start_race();
            break;
        case STATE_OVER:
            if (over_frame()) {
                scores_start((int8_t)score_place(career.score + 1));
                game_state = STATE_SCORES;
            }
            break;
        case STATE_SCORES:
            if (scores_frame())
                enter_title();
            break;
        }

        gfx_prepare();
        if (game_state <= STATE_FLAG && !paused) {
            items_draw();
            if (game_state != STATE_TITLE) {
                map_draw();
                if (game_state != STATE_FLAG)
                    countdown_draw();
            }
        }
    }
}
