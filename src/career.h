#ifndef CAREER_H
#define CAREER_H

#include <stdbool.h>
#include <stdint.h>
#include "track.h"

/* A player's run through the tracks, from the title to the last try. */
enum { UP_ENGINE, UP_GEARBOX, UP_TYRES, UP_TURBO, UP_COUNT };
#define UP_MAX 4
#define CREDITS 2 /* tries in reserve, after this one */
#define ROUND_WINS 6

typedef struct
{
    uint16_t score;   /* in tens */
    uint8_t wrenches;
    uint8_t up[UP_COUNT];
    uint8_t credits;
    uint8_t round;    /* one for every ROUND_WINS won */
    uint8_t races;    /* won */
} career_t;
extern career_t career;

void career_start(void);
void career_points(uint16_t tens);
/* Wrenches for points: a few at a time, or all once there's nothing left to buy. */
#define CASH_LOT 5
#define CASH_TENS 20 /* each */
bool upgrades_full(void);
uint8_t cash_count(void); /* how many go next */
bool cash_in(void);
uint8_t upgrade_cost(uint8_t which);  /* wrenches; 0 when it's at the top */
bool upgrade_buy(uint8_t which);

/* What's kept: SAVE:megaracer.dat */
#define SCORES 6
#define NAME_LEN 3
typedef struct
{
    char name[NAME_LEN + 1];
    uint16_t score;
    uint8_t races;
} score_t;
enum { LEVEL_EASY = -1, LEVEL_NORMAL, LEVEL_EXPERT };
typedef struct
{
    uint16_t magic;
    uint8_t version;
    uint8_t reached : 4;         /* 1 to 6: the furthest track, for version 2.0. All are open now */
    int8_t level : 4;            /* a LEVEL_; 0 in saves from before there were any */
    score_t scores[SCORES];
    uint16_t best_race[NUM_TRACKS]; /* the quickest wins, in frames; 0 for none */
    uint8_t sum;
} save_t;
extern save_t saved;
void save_load(void);
bool save_store(void);
bool any_record(void);
void records_clear(void);
/* Where a score comes in the table, or SCORES. */
uint8_t score_place(uint16_t score);
void score_insert(uint8_t place, const char *name);

#endif
