#include <rp6502.h>
#include "engine.h"
#include "xram.h"

/*
 * Two voices are the player's engine: a sawtooth that rasps wider on the gas, and a square an octave under it, a
 * little out of tune. The revs climb through four gears. The third is the nearest rival, on the side it's on;
 * the fourth is the tyres' noise. The notes are held all through the race, and a held note's level is its decay
 * level, so only that and the pitch change.
 */

enum { SAW, SUB, RIVAL, TYRES };
#define CH(n, field) (XRAM_PSG + (n) * sizeof(psg_channel_t) + offsetof(psg_channel_t, field))
#define SILENT 15

static const int16_t gear_top[4] = {150, 290, 430, 32767}; /* in speed */
static uint8_t gear, shift;
static uint16_t revs; /* in the PSG's freq */
static bool running;

static void level(uint8_t n, uint8_t l)
{
    xram0_poke8(CH(n, decay), (uint8_t)(l << 4));
}

void engine_start(void)
{
    static const psg_channel_t note[4] = {
        {PSG_FREQ_HZ(50), 150, 0x90, 0xF0, PSG_WAVE_SAWTOOTH | 4, PSG_PAN(0) | PSG_GATE, 0},
        {PSG_FREQ_HZ(25), 90, 0x90, 0xF0, PSG_WAVE_SQUARE | 4, PSG_PAN(0) | PSG_GATE, 0},
        {PSG_FREQ_HZ(50), 120, 0x90, 0xF0, PSG_WAVE_SAWTOOTH | 4, PSG_PAN(0) | PSG_GATE, 0},
        {PSG_FREQ_HZ(900), 255, 0x90, 0xF0, PSG_WAVE_NOISE | 4, PSG_PAN(0) | PSG_GATE, 0},
    };
    if (running)
        return;
    running = true;
    gear = shift = 0;
    revs = PSG_FREQ_HZ(50);
    xram0_write(XRAM_PSG, note, sizeof(note));
}

void engine_stop(void)
{
    running = false;
    for (uint8_t n = 0; n < 4; n++)
        xram0_poke8(CH(n, pan_gate), 0);
}

void engine_update(int16_t speed, bool gas, bool boost, int16_t slide, int16_t near_dx, uint16_t near_px, int16_t near_speed)
{
    if (!running)
        return;
    if (speed < 0)
        speed = -speed;

    /* Change up at a gear's top, down a little under the last one's. */
    if (speed > gear_top[gear]) {
        gear++;
        shift = 5;
    } else if (gear && speed < gear_top[gear - 1] - 30) {
        gear--;
    }
    int16_t over = gear ? speed - gear_top[gear - 1] + 30 : speed;
    uint16_t want = PSG_FREQ_HZ(46) + (gear ? 90 : 0) + gear * 18 + (uint16_t)over + ((uint16_t)over >> 1);
    if (gas && speed < 40)
        want += 60; /* revving on the grid */
    if (boost)
        want += 70;
    if (shift) {
        shift--;
        gas = false;
    }
    revs = want > revs ? revs + ((want - revs) >> 2) : revs - ((revs - want) >> 2);
    xram0_poke16(CH(SAW, freq), revs);
    xram0_poke16(CH(SUB, freq), (revs >> 1) + 2);
    xram0_poke8(CH(SAW, duty), gas ? 215 : 120);
    level(SAW, gas ? 11 : 12);
    level(SUB, gas ? 12 : 13);

    if (near_px < 120) {
        int8_t pan = near_dx > 60 ? 60 : near_dx < -60 ? -60 : (int8_t)near_dx;
        if (near_speed < 0)
            near_speed = -near_speed;
        xram0_poke16(CH(RIVAL, freq), PSG_FREQ_HZ(62) + (uint16_t)near_speed);
        xram0_poke8(CH(RIVAL, pan_gate), PSG_PAN(pan) | PSG_GATE);
        level(RIVAL, near_px < 40 ? 12 : near_px < 80 ? 13 : 14);
    } else {
        level(RIVAL, SILENT);
    }
    level(TYRES, slide > 230 ? 11 : slide > 130 ? 12 : slide > 90 ? 13 : SILENT);
}
