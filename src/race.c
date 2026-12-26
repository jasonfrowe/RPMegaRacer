#include <string.h>
#include "career.h"
#include "gfx.h"
#include "hud.h"
#include "input.h"
#include "items.h"
#include "log.h"
#include "race.h"
#include "rng.h"
#include "sfx.h"
#include "track.h"
#include "trig.h"

Racer racers[NUM_CARS];
GameState game_state = STATE_TITLE;
uint16_t state_timer;
uint8_t finish_order;
/* Copies of these in the loops that call them cost more RAM than there is to spare. */
#define NOINLINE __attribute__((noinline))

volatile bool no_crash;
volatile bool autopilot;
volatile bool autopilot_drs;
bool race_log;
bool paused;

static uint8_t rescue_cooldown;
static int8_t player_steer;

/* Race statistics, printed to the console for tools/playtest.py. */
uint16_t stat_wall_hits[NUM_CARS];
uint16_t stat_car_hits[NUM_CARS];
uint8_t stat_reverses[NUM_CARS];
uint8_t stat_rescues[NUM_CARS];
uint8_t stat_crashes[NUM_CARS];
uint16_t race_clock;
static uint8_t ticks, wrong_way;
static uint8_t through; /* a bit for each car that's past the gate, and not yet back on the road */

/* After wp or lap changes: it's asked for a lot, and it's a multiply. */
NOINLINE static void count_progress(Racer *r)
{
    r->progress = (int16_t)r->lap * path_n + r->wp;
}

/* Squared distance to a racing line point, each axis capped at 127 px. */
static uint16_t square[128]; /* made in race_setup(): the 6502 has no multiply */

static uint16_t dist2(int16_t px, int16_t py, uint8_t i)
{
    int16_t dx = path_x[i] - px;
    int16_t dy = path_y[i] - py;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    return square[dx > 127 ? 127 : (uint8_t)dx] + square[dy > 127 ? 127 : (uint8_t)dy];
}

/* Keep wp on the nearest point, moving along the loop only, so a car can't
 * skip ahead to a part of the track that happens to be close by. Crossing
 * point 0 counts a lap, either way. */
static void track_progress(Racer *r)
{
    int16_t px = PX(r->car.x);
    int16_t py = PX(r->car.y);
    uint8_t i = r->wp;
    uint16_t di = dist2(px, py, i);
    bool moved = false;
    for (uint8_t k = 0; k < 4; k++) {
        uint8_t n = path_next(i);
        uint16_t dn = dist2(px, py, n);
        if (dn > di)
            break;
        if (n == 0)
            r->lap++;
        i = n;
        di = dn;
        moved = true;
    }
    if (!moved) {
        uint8_t p = path_prev(i);
        if (dist2(px, py, p) < di) {
            if (i == 0)
                r->lap--;
            i = p;
        }
    }
    if (i != r->wp) {
        r->wp = i;
        count_progress(r);
    }
    if (moved)
        r->idle = 0;
    else if (r->idle < 0xFFFF)
        r->idle++;
}

/* Grid: two by two behind the line, the player third. */
static const uint8_t grid_slot[NUM_CARS] = {2, 0, 1, 3};

void race_setup(void)
{
    for (uint8_t i = 0; i < NUM_CARS; i++) {
        Racer *r = &racers[i];
        memset(r, 0, sizeof(*r));
        uint8_t slot = grid_slot[i];
        uint8_t idx = (uint8_t)(path_n - 2 - 3 * (slot >> 1));
        uint8_t h = path_heading[idx];
        int16_t off = (slot & 1) ? 10 : -10;
        if (off > (int16_t)path_room_r[idx]) off = path_room_r[idx];
        if (off < -(int16_t)path_room_l[idx]) off = -(int16_t)path_room_l[idx];
        int16_t x = path_x[idx] + ((off * COS(h)) >> 7);
        int16_t y = path_y[idx] - ((off * SIN(h)) >> 7);
        car_place(&r->car, x, y, h);
        r->car.accel = ACCEL_BASE;
        r->car.grip = trk.grip;
        car_hidden[i] = false;
        car_alt[i] = 0;
        r->wp = idx;
        count_progress(r);
        r->place = slot + 1;
        if (i != PLAYER)
            ai_init(r, i);
    }
    finish_order = 0;
    memset(stat_wall_hits, 0, sizeof(stat_wall_hits));
    memset(stat_car_hits, 0, sizeof(stat_car_hits));
    memset(stat_reverses, 0, sizeof(stat_reverses));
    memset(stat_rescues, 0, sizeof(stat_rescues));
    for (uint8_t i = 1; i < 128; i++)
        square[i] = square[i - 1] + 2 * i - 1;
    memset(stat_crashes, 0, sizeof(stat_crashes));
    race_clock = 0;
    ticks = wrong_way = through = 0;
    rescue_cooldown = 0;
    player_steer = 0;
    paused = false;
    /* What the shop has fitted. */
    racers[PLAYER].car.grip += career.up[UP_TYRES] * 9;
    items_setup();
}

uint8_t drs_time(void)
{
    return DRS_TIME + career.up[UP_TURBO] * 10;
}

/* A place back on the racing line, a little ahead, clear of other cars. */
NOINLINE static uint8_t free_point(const Racer *r)
{
    uint8_t i = path_add(r->wp, 1);
    for (uint8_t tries = 0; tries < 6; tries++) {
        bool clear = true;
        for (uint8_t j = 0; j < NUM_CARS; j++) {
            Racer *o = &racers[j];
            if (o == r)
                continue;
            int16_t dx = PX(o->car.x) - path_x[i];
            int16_t dy = PX(o->car.y) - path_y[i];
            if (dx > -16 && dx < 16 && dy > -16 && dy < 16)
                clear = false;
        }
        if (clear)
            break;
        i = path_add(i, 2);
    }
    /* Don't hand out a lap for a rescue across the line. */
    if (i < r->wp)
        i = r->wp;
    return i;
}

NOINLINE static void put_down(Racer *r, uint8_t i)
{
    stat_rescues[r - racers]++;
    car_place(&r->car, path_x[i], path_y[i], path_heading[i]);
    r->wp = i;
    count_progress(r);
    r->lane = r->lane_goal = 0;
    r->stuck = r->reverse = 0;
    r->idle = 0;
}

void race_rescue(Racer *r)
{
    put_down(r, free_point(r));
}

/* The helicopter: it comes while the wreck burns, and carries the car to where race_rescue() would put it.
 * There it's put down, though another car may be there by then: a new place would make the picture jump. */
static uint8_t fly_to;
#define WAIT_FRAMES 44
#define FLY_FRAMES 40

void race_airlift(Racer *r, bool wreck)
{
    uint8_t n = (uint8_t)(r - racers);
    Car *c = &r->car;
    through &= ~(1 << n);
    r->out = OUT_WAIT;
    r->out_left = WAIT_FRAMES;
    r->boost = 0;
    c->vx = c->vy = c->speed = 0;
    c->slip = c->extra = 0;
    c->slide = c->impact = 0;
    car_hidden[n] = wreck;
    if (n == PLAYER) {
        r->drs_timer = 0;
        heli_fetch(PX(c->x), PX(c->y), WAIT_FRAMES);
        if (!wreck)
            sfx_play(SFX_CHOPPER, SFX_PRI_EVENT);
    }
}

NOINLINE static void crash(Racer *r)
{
    uint8_t n = (uint8_t)(r - racers);
    int16_t x = PX(r->car.x), y = PX(r->car.y);
    stat_crashes[n]++;
    boom(x, y);
    for (uint8_t i = 0; i < 5; i++)
        puff(x, y, true);
    race_airlift(r, true);
    if (n == PLAYER) {
        sfx_play(SFX_CRASH, SFX_PRI_TOP);
        hud_message("CRASH!", C_RED, 60);
    }
}

NOINLINE static void out_step(Racer *r)
{
    uint8_t n = (uint8_t)(r - racers);
    Car *c = &r->car;
    if (r->out == OUT_WAIT) {
        if (--r->out_left)
            return;
        if (n != PLAYER) {
            /* A rival's crew is quicker, and not worth a helicopter. */
            r->out = OUT_NOT;
            car_hidden[n] = false;
            race_rescue(r);
            return;
        }
        uint8_t i = fly_to = free_point(r);
        r->out = OUT_FLY;
        r->out_left = FLY_FRAMES;
        r->fly_x = (int16_t)((FROM_PX(path_x[i]) - c->x) / FLY_FRAMES);
        r->fly_y = (int16_t)((FROM_PX(path_y[i]) - c->y) / FLY_FRAMES);
        c->heading = (uint16_t)path_heading[i] << 8;
        car_hidden[n] = false;
        return;
    }
    c->x += r->fly_x;
    c->y += r->fly_y;
    uint8_t up = r->out_left > FLY_FRAMES / 2 ? FLY_FRAMES - r->out_left : r->out_left;
    car_alt[n] = up > 12 ? 12 : up;
    heli_at(PX(c->x), PX(c->y) - car_alt[n]);
    if (--r->out_left == 0) {
        r->out = OUT_NOT;
        car_alt[n] = 0;
        put_down(r, fly_to);
        heli_leave();
    }
}

/* The player's steering eases in over a few frames, so a tap is a small
 * correction and holding it is full lock. Letting go, or reversing, is
 * immediate. */
#define STEER_RAMP 3

static int8_t steer_ramp(int8_t want)
{
    if (want == 0 || (want > 0) != (player_steer > 0))
        player_steer = 0;
    if (player_steer < want) {
        player_steer += STEER_RAMP;
        if (player_steer > want)
            player_steer = want;
    } else if (player_steer > want) {
        player_steer -= STEER_RAMP;
        if (player_steer < want)
            player_steer = want;
    }
    return player_steer;
}

static void player_drive(Racer *r)
{
    Car *c = &r->car;
    c->gas = input_gas();
    c->brake = input_brake() && !c->gas;
    static const uint8_t lock[UP_MAX + 1] = {27, 30, 32, 35, 37}; /* 85% of a rival's, to 116% */
    c->steer = (int8_t)((steer_ramp(input_steer()) * lock[career.up[UP_TYRES]]) >> 4);

    if (rescue_cooldown)
        rescue_cooldown--;
    if (is_action_just_pressed(ACTION_RESCUE) && !rescue_cooldown) {
        race_airlift(r, false);
        rescue_cooldown = 90;
        return;
    }
    if (is_action_just_pressed(ACTION_ALT_FIRE) && r->drs_charge >= DRS_FULL && !r->drs_timer) {
        r->drs_charge = 0;
        r->drs_timer = drs_time();
        sfx_play(SFX_DRS, SFX_PRI_EVENT);
    }
}

/* Is a ahead of b in the race? */
static bool ahead(const Racer *a, const Racer *b)
{
    if (a->finished || b->finished) {
        if (!b->finished)
            return true;
        if (!a->finished)
            return false;
        return a->place < b->place;
    }
    int16_t gap = race_progress(a) - race_progress(b);
    return gap ? gap > 0 : a < b; /* level: any order, but no two in one place */
}

NOINLINE static void update_places(void)
{
    for (uint8_t i = 0; i < NUM_CARS; i++) {
        Racer *r = &racers[i];
        if (r->finished)
            continue;
        uint8_t place = 1;
        for (uint8_t j = 0; j < NUM_CARS; j++)
            if (j != i && ahead(&racers[j], r))
                place++;
        r->place = place;
    }
}

static void update_drs(void)
{
    Racer *p = &racers[PLAYER];
    uint16_t engine = ACCEL_BASE + career.up[UP_ENGINE] * 13; /* 5% a step */
    p->drs_in_range = false;
    for (uint8_t j = 1; j < NUM_CARS; j++) {
        if (racers[j].place + 1 == p->place && !racers[j].finished) {
            int16_t gap = race_progress(&racers[j]) - race_progress(p);
            p->drs_in_range = gap >= 0 && gap <= DRS_RANGE;
        }
    }
    if (p->drs_timer) {
        p->drs_timer--;
        p->car.accel = engine + DRS_ACCEL + career.up[UP_TURBO] * 3;
        return;
    }
    p->car.accel = engine;
    if (p->place > 1 && !p->finished && p->drs_charge < DRS_FULL) {
        /* Charges slowly anywhere behind the leader, fast when close
         * behind the car ahead: it's a tool for passing. */
        uint8_t add = p->drs_in_range ? 3 : (ticks & 1);
        if (career.up[UP_TURBO] > 1)
            add += ticks & 1;
        p->drs_charge = p->drs_charge + add > DRS_FULL ? DRS_FULL : p->drs_charge + add;
    }
}

/* Gentle rubber banding: at most about 10% more or less engine. */
static void update_rubber_band(void)
{
    Racer *p = &racers[PLAYER];
    int16_t pp = race_progress(p);
    for (uint8_t i = 1; i < NUM_CARS; i++) {
        Racer *r = &racers[i];
        int16_t adj = 0;
        if (!p->finished && !r->finished) {
            int16_t gap = pp - race_progress(r); /* + when the player leads */
            if (gap > 8)
                gap = 8;
            if (gap < -10)
                gap = -10;
            adj = gap * 3;
            /* No catching up on a player who is using DRS to pass. */
            if (p->drs_timer && adj > 0)
                adj = 0;
        }
        r->car.accel = (uint16_t)((int16_t)r->skill + adj);
    }
}

/* Tyre smoke, a car each frame, and a car's knocks. */
static void effects(uint8_t i)
{
    Racer *r = &racers[i];
    const Car *c = &r->car;
    if (((ticks + i) & 3) == 0 && (c->slide > 150 || r->boost || (i == PLAYER && (r->drs_timer || (career.up[UP_GEARBOX] && c->gas && c->speed < 224))))) {
        uint8_t a = (uint8_t)(c->heading >> 8);
        puff(PX(c->x) + (SIN(a) >> 4), PX(c->y) + (COS(a) >> 4), r->boost || (i == PLAYER && r->drs_timer));
    }
    if (c->wall_hit == 7) {
        stat_wall_hits[i]++;
        if (c->impact > 180) {
            puff(PX(c->x), PX(c->y), true);
            if (i == PLAYER)
                sfx_play(SFX_WALL, SFX_PRI_HIT);
        }
    }
    if (c->car_hit == 7) {
        stat_car_hits[i]++;
        if (i == PLAYER)
            sfx_play(SFX_BUMP, SFX_PRI_LOW);
    }
}

/* A shortcut: from before its gate to after it, the points between are skipped. The far side is a wide road, that may be
 * joined at any angle: missing it would lose the car a whole lap. */
static void take_shortcut(Racer *r)
{
    if (!trk.gate_w)
        return;
    uint8_t bit = 1 << (r - racers);
    if (r->wp + 12 < trk.gate_from || r->wp >= trk.gate_to) {
        through &= ~bit;
        return;
    }
    int16_t px = PX(r->car.x), py = PX(r->car.y);
    if (px >= (int16_t)trk.gate_x && px < (int16_t)(trk.gate_x + trk.gate_w) && py >= (int16_t)trk.gate_y && py < (int16_t)(trk.gate_y + trk.gate_h))
        through |= bit;
    if (!(through & bit))
        return;
    for (uint8_t i = trk.gate_to - 3; i <= trk.gate_to + 12; i += 3) {
        if (dist2(px, py, i) >= 30 * 30)
            continue;
        through &= ~bit;
        r->wp = i;
        count_progress(r);
        r->idle = 0;
        if (race_log)
            log_num("CUT car", r - racers), log_str("\n");
        if (r == &racers[PLAYER] && !r->finished) {
            career_points(25);
            hud_message("SHORTCUT! +250", C_GREEN, 60);
            sfx_play(SFX_COIN, SFX_PRI_EVENT);
        }
        return;
    }
}

NOINLINE static void lap_done(uint8_t i, uint8_t lap)
{
    Racer *r = &racers[i];
    uint16_t t = race_clock - r->lap_start;
    if (race_log) {
        log_num("LAP car", i);
        log_num(" lap", lap);
        log_time(t);
        log_str("\n");
    }
    r->lap_start = race_clock;
    if (i != PLAYER)
        return;
    if (lap + 1 == trk.laps) {
        sfx_play(SFX_FINAL, SFX_PRI_EVENT);
        hud_message("FINAL LAP!", C_YELLOW, 120);
    } else if (lap < trk.laps) {
        static char buf[] = "LAP 0:00.00";
        put_time(buf + 4, t);
        sfx_play(SFX_LAP, SFX_PRI_EVENT);
        hud_message(buf, C_WHITE, 90);
    }
}

static void watch_way(void)
{
    const Racer *p = &racers[PLAYER];
    int8_t d = (int8_t)((uint8_t)(p->car.heading >> 8) - path_heading[p->wp]);
    if (p->finished || p->out || p->car.slip || p->car.speed < 90 || (d < 88 && d > -88)) {
        wrong_way = 0;
    } else if (++wrong_way == 40) {
        hud_message("WRONG WAY!", C_RED, 40);
        wrong_way = 0;
    }
}

void race_step(void)
{
    ticks++;
    for (uint8_t i = 0; i < NUM_CARS; i++) {
        Racer *r = &racers[i];
        if (r->out)
            continue;
        if (i == PLAYER && !autopilot && !r->finished) {
            player_drive(r);
        } else {
            /* It's slow, and 30 times a second is plenty: two cars a frame. */
            if ((ticks ^ i) & 1)
                ai_drive(r);
            /* On autopilot, the player's car opens DRS when it can pass. */
            if (i == PLAYER && autopilot_drs && r->drs_charge >= DRS_FULL && r->drs_in_range) {
                r->drs_charge = 0;
                r->drs_timer = drs_time();
            }
        }
        r->car.extra = 0;
        if (r->boost) {
            r->boost--;
            r->car.extra = BOOST_ACCEL;
            r->car.gas = true;
        } else if (i == PLAYER && r->car.speed < LOW_GEAR) {
            r->car.extra = career.up[UP_GEARBOX] * 55;
        }
    }

    update_drs();
    if ((ticks & 7) == 0)
        update_rubber_band();

    for (uint8_t i = 0; i < NUM_CARS; i++) {
        Racer *r = &racers[i];
        if (r->out) {
            out_step(r);
            continue;
        }
        car_update(&r->car);
        if (r->car.impact > CRASH_SPEED && !r->finished && !no_crash) {
            crash(r);
            continue;
        }
        effects(i);
    }

    /* The player gives a little less ground in a shove than the AI does. */
    for (uint8_t i = 0; i < NUM_CARS; i++)
        for (uint8_t j = i + 1; j < NUM_CARS; j++)
            if (!racers[i].out && !racers[j].out)
                car_contact(&racers[i].car, &racers[j].car, i == PLAYER ? 100 : 128);

    for (uint8_t i = 0; i < NUM_CARS; i++) {
        Racer *r = &racers[i];
        if (r->out)
            continue;
        int8_t lap = r->lap;
        take_shortcut(r);
        track_progress(r);
        if (r->lap > lap && !r->finished) {
            if (lap > 0 && lap == r->laps_done + 1) {
                r->laps_done = (uint8_t)lap;
                lap_done(i, (uint8_t)lap);
            } else if (lap == 0 && !r->laps_done) {
                r->lap_start = race_clock;
            }
        }
        if (!r->finished && r->lap > (int8_t)trk.laps) {
            r->finished = true;
            r->place = ++finish_order;
            update_places(); /* the others', at once: the results show them */
            r->time = race_clock;
            if (race_log) {
                log_num("FINISH car", i);
                log_num(" place", r->place);
                log_time(race_clock);
                log_num(" walls", stat_wall_hits[i]);
                log_num(" bumps", stat_car_hits[i]);
                log_num(" reverses", stat_reverses[i]);
                log_num(" rescues", stat_rescues[i]);
                log_num(" crashes", stat_crashes[i]);
                log_str("\n");
            }
        }
    }
    race_clock++;
    if ((ticks & 3) == 0)
        update_places();
    watch_way();
    items_step();
}
