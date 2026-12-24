#ifndef ENGINE_H
#define ENGINE_H

#include <stdbool.h>
#include <stdint.h>

/* The engines and tyres, on the PSG's channels 0-3. */
void engine_start(void);
void engine_stop(void);
/* Each frame: the player's speed, and what the driver is at; how far the nearest other car is (px, and to which
 * side), and its speed. */
void engine_update(int16_t speed, bool gas, bool boost, int16_t slide, int16_t near_dx, uint16_t near_px, int16_t near_speed);

#endif
