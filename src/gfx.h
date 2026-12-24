#ifndef GFX_H
#define GFX_H

#include <stdint.h>
#include "xram.h"

/* What plane 2 shows; the track and the cars are always behind it. */
typedef enum
{
    VIEW_NONE,
    VIEW_RACE,    /* two rows of HUD, then the trees and bridges */
    VIEW_MESSAGE, /* the same, with a third row for a message */
    VIEW_TEXT,    /* all text */
    VIEW_TITLE,   /* the logo, and text under it */
} View;
#define TITLE_TEXT_ROW 16 /* the first row of text under the logo */

/* The sprites, by what they're for. */
enum
{
    LOW_OIL,             /* 3 */
    LOW_GATE = 3,
    LOW_PICKUP,          /* 4 */
};
enum
{
    TOP_PUFF,            /* 10: smoke and sparks */
    TOP_BOOM = 10,       /* 2 */
    TOP_TORNADO = 12,
    TOP_HELI,
    TOP_COUNT,           /* 3, 2, 1 */
    TOP_GO,
    TOP_MAP,
    TOP_DOT,             /* 4 */
    TOP_ICON = 21,       /* 7: pictures for the HUD and the menus */
};
#define NUM_PUFFS 10
#define NUM_ICONS 7

extern int16_t scroll_x, scroll_y;
extern uint8_t car_alt[NUM_CARS];  /* px up in the air */
extern bool car_hidden[NUM_CARS];

void gfx_init(void);
void gfx_view(View v);
void gfx_blank(void);     /* until the next gfx_view() */
/* Straight after VSYNC: sends what gfx_prepare() and the sprite calls worked out. */
void gfx_commit(void);
/* The view follows the player's car (or whichever is watched), then the cars. */
void gfx_prepare(void);
extern uint8_t watched;

/* Sprites, by their centre in the world, or left and top on the screen. */
void low_put(uint8_t i, int16_t x, int16_t y, uint16_t img);
void top_put(uint8_t i, int16_t x, int16_t y, uint16_t img);
void top_at(uint8_t i, int16_t left, int16_t top, uint16_t img);
void low_hide(uint8_t i);
void top_hide(uint8_t i);
void sprites_hide(void);

#endif
