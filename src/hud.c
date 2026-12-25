#include <rp6502.h>
#include <string.h>
#include "career.h"
#include "gfx.h"
#include "hud.h"
#include "race.h"
#include "track.h"
#include "xram.h"

__attribute__((noinline)) void text(uint8_t x, uint8_t y, const char *s, uint8_t colour)
{
    RIA.addr0 = XRAM_TXT + (y * TXT_COLS + x) * sizeof(mode1_4bpp_data_t);
    RIA.step0 = 1;
    while (*s) {
        RIA.rw0 = (uint8_t)*s++;
        RIA.rw0 = colour;
    }
}

__attribute__((noinline)) void text_center(uint8_t y, const char *s, uint8_t colour)
{
    text((uint8_t)((TXT_COLS - strlen(s)) / 2), y, s, colour);
}

__attribute__((noinline)) void text_fill(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t glyph, uint8_t colour)
{
    while (h--) {
        RIA.addr0 = XRAM_TXT + (y++ * TXT_COLS + x) * sizeof(mode1_4bpp_data_t);
        RIA.step0 = 1;
        for (uint8_t i = 0; i < w; i++) {
            RIA.rw0 = glyph;
            RIA.rw0 = colour;
        }
    }
}

/* A panel with a double line round it (code page 437). */
void text_box(uint8_t x, uint8_t y, uint8_t w, uint8_t h)
{
    const uint8_t c = ON(C_NAVY, C_BLUE);
    text_fill(x, y, w, h, ' ', c);
    text_fill(x + 1, y, w - 2, 1, 0xCD, c);
    text_fill(x + 1, y + h - 1, w - 2, 1, 0xCD, c);
    text_fill(x, y + 1, 1, h - 2, 0xBA, c);
    text_fill(x + w - 1, y + 1, 1, h - 2, 0xBA, c);
    text_fill(x, y, 1, 1, 0xC9, c);
    text_fill(x + w - 1, y, 1, 1, 0xBB, c);
    text_fill(x, y + h - 1, 1, 1, 0xC8, c);
    text_fill(x + w - 1, y + h - 1, 1, 1, 0xBC, c);
}

void text_clear(void)
{
    xram0_set(XRAM_TXT, 0, TXT_ROWS * TXT_COLS * sizeof(mode1_4bpp_data_t));
}

__attribute__((noinline)) char *put_num(char *p, uint16_t v, uint8_t width, char lead)
{
    p[width] = 0;
    for (uint8_t i = width; i--;) {
        p[i] = (v || i == width - 1) ? (char)('0' + v % 10) : lead;
        v /= 10;
    }
    return p + width;
}

char *put_time(char *p, uint16_t frames)
{
    uint16_t s = frames / 60;
    *p++ = (char)('0' + s / 60 % 10);
    *p++ = ':';
    p = put_num(p, s % 60, 2, '0');
    *p++ = '.';
    return put_num(p, (frames % 60) * 5 / 3, 2, '0');
}

void text_score(uint8_t x, uint8_t y, uint16_t tens, uint8_t colour)
{
    char buf[7];
    put_num(buf, tens, 5, ' ');
    buf[5] = '0';
    buf[6] = 0;
    if (!tens)
        buf[4] = ' ';
    text(x, y, buf, colour);
}

static const char *const ordinal[] = {"1ST", "2ND", "3RD", "4TH"};
static uint8_t turn, message_left;

void hud_start(void)
{
    text_fill(0, 0, TXT_COLS, 2, ' ', BAR);
    text_fill(0, 2, TXT_COLS, 1, ' ', C_NONE);
    message_left = 0;
    turn = 0;
    gfx_view(VIEW_RACE);
    for (uint8_t i = 0; i < 8; i++)
        hud_race();
}

void hud_message(const char *s, uint8_t colour, uint8_t frames)
{
    /* The race behind the title or the results mustn't bring its messages up over them. */
    if (game_state < STATE_COUNTDOWN || game_state > STATE_FLAG)
        return;
    text_fill(0, 2, TXT_COLS, 1, ' ', C_NONE);
    uint8_t w = (uint8_t)strlen(s), x = (uint8_t)((TXT_COLS - w) / 2);
    text_fill(x - 1, 2, w + 2, 1, ' ', ON(C_NAVY, colour));
    text(x, 2, s, ON(C_NAVY, colour));
    message_left = frames;
    gfx_view(VIEW_MESSAGE);
}

void hud_hearts(uint8_t x, uint8_t y)
{
    for (uint8_t i = 0; i < CREDITS; i++)
        text_fill(x + i, y, 1, 1, 0x03, ON(C_NAVY, i < career.credits ? C_RED : C_FADED));
}

void hud_race(void)
{
    const Racer *p = &racers[PLAYER];
    char buf[16];

    if (message_left && --message_left == 0)
        gfx_view(VIEW_RACE);

    /* A part a frame, to spread the work: the clock every other one. */
    turn++;
    if (turn & 1) {
        put_time(buf, p->finished ? p->time : race_clock);
        text(11, 0, buf, BAR);
        return;
    }
    switch (turn >> 1 & 3) {
    case 0: {
        int8_t lap = p->lap < 1 ? 1 : p->lap > trk.laps ? trk.laps : p->lap;
        memcpy(buf, "LAP 1/5", 8);
        buf[4] = (char)('0' + lap);
        buf[6] = (char)('0' + trk.laps);
        text(1, 0, buf, lap == trk.laps ? ON(C_NAVY, C_YELLOW) : BAR);
        text(21, 0, ordinal[p->place - 1], ON(C_NAVY, p->place == 1 ? C_GREEN : C_YELLOW));
        break;
    }
    case 1: {
        /* DRS: a bar, and its state */
        uint8_t seg, col;
        const char *state;
        if (p->drs_timer) {
            uint8_t part = (uint8_t)(drs_time() / 10);
            seg = (uint8_t)((p->drs_timer + part - 1) / part);
            col = C_YELLOW;
            state = "OPEN    ";
        } else if (p->drs_charge >= DRS_FULL) {
            seg = 10;
            col = (turn & 16) ? C_CYAN : C_WHITE;
            state = "READY!  ";
        } else {
            seg = (uint8_t)(p->drs_charge / (DRS_FULL / 10));
            col = p->drs_in_range ? C_GREEN : C_ORANGE;
            state = p->drs_in_range ? "IN RANGE" : p->place == 1 ? "LEADING " : "        ";
        }
        text(1, 1, "DRS", BAR);
        if (seg > 10) seg = 10;
        text_fill(5, 1, 10, 1, 0xB0, ON(C_NAVY, C_EDGE));
        text_fill(5, 1, seg, 1, 0xDB, ON(C_NAVY, col));
        text(16, 1, state, ON(C_NAVY, col));
        break;
    }
    case 2: {
        int16_t sp = p->car.speed < 0 ? -p->car.speed : p->car.speed;
        put_num(buf, (uint16_t)sp >> 2, 3, ' ');
        text(33, 1, buf, ON(C_NAVY, C_CYAN));
        text(36, 1, "MPH", ON(C_NAVY, C_GREY));
        break;
    }
    case 3:
        buf[0] = 'x';
        put_num(buf + 1, career.wrenches, 2, '0');
        text(28, 0, buf, BAR);
        text_score(33, 0, career.score, ON(C_NAVY, C_YELLOW));
        hud_hearts(28, 1);
        break;
    }
}
