#ifndef RACE_H
#define RACE_H

#include <stdbool.h>
#include <stdint.h>
#include "car.h"
#include "xram.h"

#define PLAYER 0

/* Straight into a wall at this speed, a car blows up. Top speed is about 500, or 620 with DRS. */
#define CRASH_SPEED 430

/* DRS: a 2.5 second boost the player charges up while behind. */
#define DRS_FULL 240
#define DRS_TIME 150     /* and more with the shop's turbo: drs_time() */
#define DRS_ACCEL 72     /* extra engine power while it's open */
#define LOW_GEAR 416     /* the gearbox pulls harder below this */
#define BOOST_TIME 32    /* frames on a boost pad's push */
#define BOOST_ACCEL 200
#define DRS_RANGE 6      /* racing line points (~48 px) to the car ahead */

typedef struct
{
    Car car;

    /* Progress */
    uint8_t wp;    /* nearest racing line point */
    int8_t lap;    /* times over the line: 1 on the first lap */
    int16_t progress; /* in points of the line, over the laps */
    uint8_t place; /* 1..NUM_CARS */
    bool finished;

    /* AI */
    int8_t lane;      /* px right of the racing line */
    int8_t lane_goal;
    int8_t lane_home;
    uint16_t skill;   /* engine power before rubber banding */
    int16_t pace;     /* corner speed trim, 1/256 of the hint */
    uint8_t stuck;    /* frames trying to move and not moving */
    uint8_t reverse;  /* frames left backing out of trouble */
    uint8_t cut;      /* a CUT_: through the gate, or not */
    uint16_t idle;    /* frames since the last new racing line point */

    uint8_t boost;    /* frames left of a pad's push */
    uint16_t time;    /* frames, once finished */
    uint16_t lap_start;
    uint8_t laps_done; /* so that backing over the line and across again is no lap */

    /* Off the road: blown up, then in the air to where it goes on */
    uint8_t out;      /* an OUT_ */
    uint8_t out_left; /* frames of it */
    int16_t fly_x, fly_y; /* 1/256 px per frame */

    /* DRS (the player's) */
    uint8_t drs_charge;
    uint8_t drs_timer;
    bool drs_in_range;
} Racer;

/* Not at the gate; keeping to the road; turning in to it; out of its far side */
enum { CUT_NO, CUT_STAY, CUT_IN, CUT_OUT };
enum { OUT_NOT, OUT_WAIT, OUT_FLY };

typedef enum
{
    STATE_TITLE,
    STATE_COUNTDOWN,
    STATE_RACING,
    STATE_FLAG,     /* home, and the race goes on until a button is pressed */
    STATE_FINISHED,
    STATE_SHOP,
    STATE_OVER,
    STATE_SCORES,
} GameState;

extern Racer racers[NUM_CARS];
extern GameState game_state;
extern uint16_t state_timer;
extern uint8_t finish_order;  /* how many cars have finished */
extern uint16_t race_clock;   /* frames since the start */
extern volatile bool autopilot;       /* the AI drives the player's car */
extern volatile bool autopilot_drs;   /* ...and uses DRS */
extern bool race_log;                 /* print laps to the console */
extern bool paused;

void race_setup(void);
void race_step(void);         /* one frame of a running race */
static inline int16_t race_progress(const Racer *r) { return r->progress; }
void race_rescue(Racer *r);     /* at once */
void race_airlift(Racer *r, bool wreck); /* by helicopter */
int8_t race_lateral(const Car *c, uint8_t i); /* px right of the racing line at point i */
uint8_t drs_time(void);

extern volatile bool no_crash;  /* for the tests */

/* AI, in ai.c */
void ai_init(Racer *r, uint8_t n);
void ai_drive(Racer *r);

#endif
