#ifndef RNG_H
#define RNG_H

#include <stdint.h>

extern uint16_t rng_x;

static inline uint8_t rng_u8(void)
{
    rng_x ^= rng_x << 7;
    rng_x ^= rng_x >> 9;
    rng_x ^= rng_x << 8;
    return (uint8_t)rng_x;
}

#endif
