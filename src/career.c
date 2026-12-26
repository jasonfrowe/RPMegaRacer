#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "career.h"

career_t career;
save_t saved;

void career_start(void)
{
    memset(&career, 0, sizeof(career));
    career.credits = CREDITS;
}

void career_points(uint16_t tens)
{
    career.score = career.score > 0xFFFF - tens ? 0xFFFF : career.score + tens;
}

uint8_t upgrade_cost(uint8_t which)
{
    uint8_t l = career.up[which];
    return l >= UP_MAX ? 0 : 2 + l * 2;
}

bool upgrade_buy(uint8_t which)
{
    uint8_t cost = upgrade_cost(which);
    if (!cost || cost > career.wrenches)
        return false;
    career.wrenches -= cost;
    career.up[which]++;
    return true;
}

bool upgrades_full(void)
{
    for (uint8_t i = 0; i < UP_COUNT; i++)
        if (career.up[i] < UP_MAX)
            return false;
    return true;
}

uint8_t cash_count(void)
{
    return career.wrenches < CASH_LOT || upgrades_full() ? career.wrenches : CASH_LOT;
}

bool cash_in(void)
{
    uint8_t n = cash_count();
    career.wrenches -= n;
    career_points((uint16_t)n * CASH_TENS);
    return n != 0;
}

/* ---- the save ---- */

#define MAGIC 0x524D /* "MR" */
#define VERSION 2 /* 1 had lap records */
static const char path[] = "SAVE:megaracer.dat", new_path[] = "SAVE:megaracer.new";

static uint8_t sum(void)
{
    const uint8_t *p = (const uint8_t *)&saved;
    uint8_t s = 0x5A;
    for (uint8_t i = 0; i < offsetof(save_t, sum); i++)
        s = (uint8_t)((s << 1 | s >> 7) + p[i]);
    return s;
}

static void defaults(void)
{
    static const char names[SCORES][NAME_LEN + 1] = {"RPM", "ACE", "ZIP", "VEE", "GAS", "OIL"};
    memset(&saved, 0, sizeof(saved));
    saved.magic = MAGIC;
    saved.version = VERSION;
    saved.reached = 1;
    for (uint8_t i = 0; i < SCORES; i++) {
        memcpy(saved.scores[i].name, names[i], NAME_LEN + 1);
        saved.scores[i].score = (uint16_t)(SCORES - i) * 200;
        saved.scores[i].races = SCORES - i;
    }
}

void save_load(void)
{
    int fd = open(path, O_RDONLY);
    int n = 0;
    if (fd >= 0) {
        n = read(fd, &saved, sizeof(saved));
        close(fd);
    }
    if (n != sizeof(saved) || saved.magic != MAGIC || saved.version < 1 || saved.version > VERSION || saved.sum != sum()
        || saved.reached < 1 || saved.reached > NUM_TRACKS
        || saved.level < LEVEL_EASY || saved.level > LEVEL_EXPERT)
        defaults();
    if (saved.version == 1) {
        saved.version = VERSION;
        records_clear();
    }
}

bool any_record(void)
{
    for (uint8_t i = 0; i < NUM_TRACKS; i++)
        if (saved.best_race[i])
            return true;
    return false;
}

void records_clear(void)
{
    memset(saved.best_race, 0, sizeof(saved.best_race));
}

/* As the RP6502 docs advise: write a new file, then rename it over the old. */
bool save_store(void)
{
    saved.sum = sum();
    int fd = open(new_path, O_WRONLY | O_CREAT | O_TRUNC);
    if (fd < 0)
        return false;
    bool ok = write(fd, &saved, sizeof(saved)) == (int)sizeof(saved) && syncfs(fd) == 0;
    if (close(fd) < 0)
        ok = false;
    return ok && rename(new_path, path) == 0;
}

uint8_t score_place(uint16_t score)
{
    uint8_t i = 0;
    while (i < SCORES && score <= saved.scores[i].score)
        i++;
    return i;
}

void score_insert(uint8_t place, const char *name)
{
    if (place >= SCORES)
        return;
    for (uint8_t i = SCORES - 1; i > place; i--)
        saved.scores[i] = saved.scores[i - 1];
    memcpy(saved.scores[place].name, name, NAME_LEN + 1);
    saved.scores[place].score = career.score;
    saved.scores[place].races = career.races;
}
