#ifndef ITEMS_H
#define ITEMS_H

#include <stdbool.h>
#include <stdint.h>
#include "race.h"

/* What's on the road besides the cars: pickups, oil, a tornado, the gate, boost pads; and smoke, blasts and the
 * helicopter. */
void items_setup(void);
void items_step(void);   /* a frame of a race */
void items_draw(void);   /* after gfx_prepare() */
void puff(int16_t x, int16_t y, bool spark);
void boom(int16_t x, int16_t y);
void heli_fetch(int16_t x, int16_t y, uint8_t frames); /* flies in, to be there after so many frames */
void heli_at(int16_t x, int16_t y);
void heli_leave(void);

extern volatile uint8_t gate_open;
extern uint16_t gate_timer; /* frames until it opens or shuts */

#endif
