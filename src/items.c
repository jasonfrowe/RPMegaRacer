#include <rp6502.h>
#include <string.h>
#include "career.h"
#include "gfx.h"
#include "hud.h"
#include "items.h"
#include "rng.h"
#include "sfx.h"
#include "track.h"
#include "trig.h"
#include "xram.h"

/* Copies of these in their callers cost more RAM than there is to spare. */
#define NOINLINE __attribute__((noinline))

enum { WRENCH, COIN, CAN };
#define PICKUPS 4
#define OILS 4
#define BOOMS 2
/* So that oil never shuts the road: px from a slick's middle to the further side of the road, and from one slick to the next,
 * across or down. A car's middle slides within 10 px of it. */
#define OIL_LANE 25
#define OIL_APART 128

typedef struct
{
    int16_t x, y;
    uint8_t kind;
    uint8_t wait; /* until it's there, in 4 frames; 0 when it is */
} pickup_t;

/* Not static: the tests read and move them. */
pickup_t pickups[PICKUPS];
int16_t oil_x[OILS], oil_y[OILS];
int16_t tornado_x, tornado_y;
volatile uint8_t gate_open;

static uint8_t oils, clock_;
static uint8_t oil_immune[NUM_CARS];

static struct { int16_t x, y; uint8_t age; bool spark; } puffs[NUM_PUFFS];
static struct { int16_t x, y; uint8_t age; } booms[BOOMS];
static uint8_t next_puff, next_boom;
#define DEAD 255

static uint8_t tornado_at, tornado_part;
static int8_t tornado_lane;
uint16_t gate_timer;
#define GATE_ROWS 8
#define GATE_BYTES 4
static uint8_t gate_was[GATE_ROWS][GATE_BYTES]; /* the walls' cells when it's open */

static int16_t heli_x, heli_y, heli_dx, heli_dy;
static enum { HELI_NONE, HELI_COMES, HELI_HELD, HELI_LEAVES } heli;
static uint8_t heli_frames;

/* ---- places on the road ---- */

NOINLINE static void spot(uint8_t i, int16_t lane, int16_t *x, int16_t *y)
{
    uint8_t h = path_heading[i];
    *x = path_x[i] + ((lane * COS(h)) >> 7);
    *y = path_y[i] - ((lane * SIN(h)) >> 7);
}

/* Somewhere on the road, not too near the walls. off_line is for oil: false if there's no lane left past it. */
NOINLINE static bool anywhere(int16_t *x, int16_t *y, bool off_line)
{
    uint8_t i = (uint8_t)(((uint16_t)rng_u8() * path_n) >> 8);
    /* Not on the grid. */
    if (i < 6 || i > path_n - 12)
        i = path_n >> 1;
    int16_t l = path_room_l[i], r = path_room_r[i];
    int16_t lane;
    if (off_line) {
        /* To the side with more room, clear of the racing line. */
        lane = r >= l ? 9 + (int16_t)(((uint16_t)rng_u8() * (uint8_t)(r > 9 ? r - 9 : 1)) >> 8)
                      : -9 - (int16_t)(((uint16_t)rng_u8() * (uint8_t)(l > 9 ? l - 9 : 1)) >> 8);
    } else {
        lane = (int16_t)(((uint16_t)rng_u8() * (uint8_t)(l + r)) >> 8) - l;
    }
    spot(i, lane, x, y);
    return !off_line || lane + l >= OIL_LANE || r - lane >= OIL_LANE;
}

/* Whether plane 1's tiles would hide part of a thing lying there: it's drawn under them. tools/make_tracks.py leaves few such
 * places on the road. hw: half its width; they're all 16 px high. */
NOINLINE static bool covered(int16_t x, int16_t y, uint8_t hw)
{
    uint8_t col = (uint8_t)((uint16_t)(x - hw) >> 3), last = (uint8_t)((uint16_t)(x + hw - 1) >> 3);
    uint8_t row = (uint8_t)((uint16_t)(y - 8) >> 3), end = (uint8_t)((uint16_t)(y + 7) >> 3);
    for (; row <= end; row++) {
        RIA.addr0 = XRAM_MAP_B + row * MAP_W_TILES + col;
        RIA.step0 = 1;
        for (uint8_t c = col; c <= last; c++)
            if (RIA.rw0)
                return true;
    }
    return false;
}

static void new_pickup(pickup_t *p)
{
    uint8_t r = rng_u8();
    p->kind = r < 130 ? WRENCH : r < 236 ? COIN : CAN; /* few cans: DRS wins races */
    anywhere(&p->x, &p->y, false);
}

/* Whether oil there would touch a boost pad, or be too near another slick. */
static bool oil_clash(uint8_t n)
{
    int16_t x, y;
    for (uint8_t k = 0; k < TRACK_PADS + n; k++) {
        uint8_t far = k >= TRACK_PADS ? OIL_APART : 32;
        if (k >= TRACK_PADS) {
            x = oil_x[k - TRACK_PADS];
            y = oil_y[k - TRACK_PADS];
        } else if (trk.pad[k].at != 255) {
            spot(trk.pad[k].at, trk.pad[k].lane, &x, &y);
        } else {
            continue;
        }
        x -= oil_x[n];
        y -= oil_y[n];
        if (x < far && x > -far && y < far && y > -far)
            return true;
    }
    return false;
}

/* ---- the gate ---- */

static void set_gate(bool open)
{
    gate_open = open;
    uint8_t col = (uint8_t)(trk.gate_x >> 4), row = (uint8_t)(trk.gate_y >> 1);
    uint8_t n = (uint8_t)(trk.gate_w >> 4), rows = (uint8_t)(trk.gate_h >> 1);
    for (uint8_t y = 0; y < rows; y++)
        for (uint8_t x = 0; x < n; x++)
            walls[row + y][col + x] = open ? gate_was[y][x] : 0xFF;
}

static bool in_gateway(void)
{
    for (uint8_t i = 0; i < NUM_CARS; i++) {
        int16_t x = PX(racers[i].car.x) - (int16_t)trk.gate_x, y = PX(racers[i].car.y) - (int16_t)trk.gate_y;
        if (x > -8 && x < (int16_t)trk.gate_w + 8 && y > -8 && y < (int16_t)trk.gate_h + 8)
            return true;
    }
    return false;
}

static void gate_step(void)
{
    if (!trk.gate_w || (gate_timer && --gate_timer))
        return;
    if (gate_open && in_gateway()) {
        gate_timer = 5; /* never on a car */
        return;
    }
    set_gate(!gate_open);
    gate_timer = (uint16_t)(gate_open ? trk.gate_open : trk.gate_shut) * 2;
    int16_t dx = PX(racers[PLAYER].car.x) - (int16_t)trk.gate_x, dy = PX(racers[PLAYER].car.y) - (int16_t)trk.gate_y;
    if (dx > -200 && dx < 200 && dy > -140 && dy < 140)
        sfx_play(SFX_GATE, SFX_PRI_LOW);
}

/* ---- */

void items_setup(void)
{
    clock_ = 0;
    memset(oil_immune, 0, sizeof(oil_immune));
    for (uint8_t i = 0; i < NUM_PUFFS; i++)
        puffs[i].age = DEAD;
    for (uint8_t i = 0; i < BOOMS; i++)
        booms[i].age = DEAD;
    for (uint8_t i = 0; i < PICKUPS; i++) {
        new_pickup(&pickups[i]);
        pickups[i].wait = (uint8_t)(i * 30 + 1);
    }
    /* Later rounds are slicker. */
    oils = trk.oil + career.round;
    if (oils > OILS)
        oils = OILS;
    for (uint8_t i = 0; i < oils; i++) {
        uint8_t tries = 100;
        while ((!anywhere(&oil_x[i], &oil_y[i], true) || oil_clash(i) || covered(oil_x[i], oil_y[i], 12)) && --tries)
            ;
        if (!tries)
            oils = i; /* no room: go without */
    }
    tornado_at = path_n >> 1;
    tornado_part = 0;
    tornado_lane = 0;
    spot(tornado_at, 0, &tornado_x, &tornado_y);
    heli = HELI_NONE;
    if (trk.gate_w) {
        uint8_t col = (uint8_t)(trk.gate_x >> 4), row = (uint8_t)(trk.gate_y >> 1);
        /* track_load() has just brought the walls back as they are when it's open. */
        for (uint8_t y = 0; y < GATE_ROWS && y < trk.gate_h / 2; y++)
            memcpy(gate_was[y], &walls[row + y][col], GATE_BYTES);
        set_gate(false);
        gate_timer = (uint16_t)trk.gate_shut * 2;
    }
}

void puff(int16_t x, int16_t y, bool spark)
{
    puffs[next_puff].x = x + (rng_u8() & 3) - 1;
    puffs[next_puff].y = y + (rng_u8() & 3) - 1;
    puffs[next_puff].age = 0;
    puffs[next_puff].spark = spark;
    if (++next_puff == NUM_PUFFS)
        next_puff = 0;
}

void boom(int16_t x, int16_t y)
{
    booms[next_boom].x = x;
    booms[next_boom].y = y;
    booms[next_boom].age = 0;
    if (++next_boom == BOOMS)
        next_boom = 0;
}

void heli_fetch(int16_t x, int16_t y, uint8_t frames)
{
    heli = HELI_COMES;
    heli_frames = frames;
    heli_dx = x < WORLD_W / 2 ? -5 : 5;
    heli_dy = 3;
    heli_x = x + heli_dx * (int16_t)frames;
    heli_y = y + heli_dy * (int16_t)frames;
}

void heli_at(int16_t x, int16_t y)
{
    heli = HELI_HELD;
    heli_x = x;
    heli_y = y;
}

void heli_leave(void)
{
    if (heli == HELI_NONE)
        return;
    heli = HELI_LEAVES;
    heli_frames = 70;
}

static bool close_to(const Car *c, int16_t x, int16_t y, uint8_t r)
{
    int16_t dx = PX(c->x) - x, dy = PX(c->y) - y;
    return dx < r && dx > -r && dy < r && dy > -r;
}

static void take(pickup_t *p)
{
    Racer *r = &racers[PLAYER];
    switch (p->kind) {
    case WRENCH:
        if (career.wrenches < 99)
            career.wrenches++;
        career_points(10);
        sfx_play(SFX_WRENCH, SFX_PRI_EVENT);
        break;
    case COIN:
        career_points(50);
        sfx_play(SFX_COIN, SFX_PRI_EVENT);
        hud_message("+500", C_YELLOW, 45);
        break;
    default:
        r->drs_charge = DRS_FULL;
        sfx_play(SFX_CHARGE, SFX_PRI_EVENT);
        hud_message("DRS CHARGED", C_CYAN, 45);
        break;
    }
    puff(p->x, p->y, true);
    puff(p->x, p->y, true);
    new_pickup(p);
    p->wait = 120 + (rng_u8() & 63);
}

static void slide(uint8_t i, uint8_t frames)
{
    Car *c = &racers[i].car;
    if (i == PLAYER) {
        c->slip = frames - career.up[UP_TYRES] * 4;
        c->spin = (rng_u8() & 1) ? 6 : -6;
        sfx_play(SFX_SPIN, SFX_PRI_HIT);
    } else {
        c->slip = frames >> 1;
        c->spin = (rng_u8() & 1) ? 1 : -1;
    }
    oil_immune[i] = 90;
}

void items_step(void)
{
    clock_++;
    const Car *me = &racers[PLAYER].car;

    /* Each pickup, every fourth frame. */
    pickup_t *p = &pickups[clock_ & 3];
    if (p->wait) {
        /* Try another place each turn until there's one where it shows. */
        if (--p->wait == 0 && covered(p->x, p->y, 8)) {
            anywhere(&p->x, &p->y, false);
            p->wait = 1;
        }
    }
    else if (!racers[PLAYER].out && !racers[PLAYER].finished && close_to(me, p->x, p->y, 13))
        take(p);

    /* One car a frame against what's on the road: none moves more than 12 px in four. */
    uint8_t i = clock_ & 3;
    Racer *r = &racers[i];
    if (oil_immune[i])
        oil_immune[i] = oil_immune[i] > 4 ? oil_immune[i] - 4 : 0;
    if (!r->out) {
        if (!oil_immune[i]) {
            for (uint8_t k = 0; k < oils; k++)
                if (close_to(&r->car, oil_x[k], oil_y[k], 10) && (r->car.speed > 200 || r->car.speed < -200))
                    slide(i, 40);
            if (trk.tornado && close_to(&r->car, tornado_x, tornado_y, 11)) {
                slide(i, 46);
                puff(tornado_x, tornado_y, false);
            }
        }
        for (uint8_t k = 0; k < TRACK_PADS && trk.pad[k].at != 255; k++) {
            int8_t d = (int8_t)(r->wp - trk.pad[k].at);
            if (d >= -1 && d <= 1 && !r->boost) {
                int8_t l = race_lateral(&r->car, r->wp) - trk.pad[k].lane;
                if (l > -11 && l < 11) {
                    r->boost = BOOST_TIME;
                    if (i == PLAYER)
                        sfx_play(SFX_BOOST, SFX_PRI_HIT);
                }
            }
        }
    }

    /* The tornado goes the wrong way round the track, from side to side. */
    if (trk.tornado && (clock_ & 1)) {
        if (++tornado_part >= 7) {
            tornado_part = 0;
            tornado_at = path_prev(tornado_at);
            tornado_lane += (int8_t)((rng_u8() & 7) - 3);
            int8_t hi = path_room_r[tornado_at], lo = -(int8_t)path_room_l[tornado_at];
            if (tornado_lane > hi) tornado_lane = hi;
            if (tornado_lane < lo) tornado_lane = lo;
        }
        int16_t x, y;
        spot(tornado_at, tornado_lane, &x, &y);
        if (tornado_x < x) tornado_x++; else if (tornado_x > x) tornado_x--;
        if (tornado_y < y) tornado_y++; else if (tornado_y > y) tornado_y--;
    }
    gate_step();
}

void items_draw(void)
{
    uint8_t t = RIA.vsync;
    for (uint8_t i = 0; i < PICKUPS; i++) {
        static const uint16_t img[3] = {IMG_WRENCH, IMG_COIN, IMG_CAN};
        pickup_t *p = &pickups[i];
        if (p->wait) {
            low_hide(LOW_PICKUP + i);
            continue;
        }
        uint8_t f = (uint8_t)((t >> 3) + i) & (p->kind == CAN ? 1 : 3);
        low_put(LOW_PICKUP + i, p->x, p->y, img[p->kind] + f * IMG_COIN_BYTES);
    }
    for (uint8_t i = 0; i < OILS; i++) {
        if (i < oils)
            low_put(LOW_OIL + i, oil_x[i], oil_y[i], IMG_OIL);
        else
            low_hide(LOW_OIL + i);
    }
    if (trk.gate_w && !gate_open)
        low_put(LOW_GATE, (int16_t)trk.gate_x + 16, (int16_t)trk.gate_y + 4, IMG_GATE);
    else
        low_hide(LOW_GATE);
    if (trk.tornado)
        top_put(TOP_TORNADO, tornado_x, tornado_y - 8, IMG_TORNADO + ((t >> 2) % 3) * IMG_TORNADO_BYTES);
    else
        top_hide(TOP_TORNADO);

    for (uint8_t i = 0; i < NUM_PUFFS; i++) {
        uint8_t a = puffs[i].age;
        if (a == DEAD) {
            top_hide(TOP_PUFF + i);
            continue;
        }
        top_put(TOP_PUFF + i, puffs[i].x, puffs[i].y,
                puffs[i].spark ? IMG_SPARK + (a >> 3 & 1) * IMG_SPARK_BYTES : IMG_SMOKE + (a >> 2) * IMG_SMOKE_BYTES);
        puffs[i].age = ++a >= 16 ? DEAD : a;
    }
    for (uint8_t i = 0; i < BOOMS; i++) {
        uint8_t a = booms[i].age;
        if (a == DEAD) {
            top_hide(TOP_BOOM + i);
            continue;
        }
        top_put(TOP_BOOM + i, booms[i].x, booms[i].y, IMG_BOOM + (a >> 3) * IMG_BOOM_BYTES);
        booms[i].age = ++a >= 32 ? DEAD : a;
    }

    if (heli == HELI_COMES) {
        heli_x -= heli_dx;
        heli_y -= heli_dy;
        if (--heli_frames == 0)
            heli = HELI_HELD;
    } else if (heli == HELI_LEAVES) {
        heli_x += heli_dx;
        heli_y -= heli_dy;
        if (--heli_frames == 0)
            heli = HELI_NONE;
    }
    if (heli == HELI_NONE)
        top_hide(TOP_HELI);
    else
        top_put(TOP_HELI, heli_x, heli_y - 14, IMG_HELI + (t >> 1 & 1) * IMG_HELI_BYTES);
}
