#ifndef TRACK_H
#define TRACK_H

#include <stdbool.h>
#include <stdint.h>

#define NUM_TRACKS 6

/* World size in pixels. */
#define WORLD_W 512
#define WORLD_H 384

#define WALL_COLS (WORLD_W / 2 / 8)
#define WALL_ROWS (WORLD_H / 2)
#define PATH_MAX 250
#define TRACK_PADS 4

/* The second part of ROM:trackN.bin, as tools/make_tracks.py packs it. */
typedef struct __attribute__((packed))
{
    uint8_t walls_[WALL_ROWS][WALL_COLS]; /* one bit for 2x2 pixels */
    uint8_t grass_[48][8];                /* one bit for each 8x8 tile */
    /* The racing line. */
    int16_t x[PATH_MAX];
    int16_t y[PATH_MAX];
    uint8_t heading[PATH_MAX];
    uint8_t room_l[PATH_MAX];
    uint8_t room_r[PATH_MAX];
    uint8_t speed[PATH_MAX]; /* 1/64 px per frame */
    uint8_t n;
    struct __attribute__((packed)) { uint8_t at; int8_t lane; } pad[TRACK_PADS]; /* boost pads; at is 255 for none */
    /* The gate of the shortcut, in px (width 0 for none), the line's points it leaves and joins, and how long it
     * stays open and shut, in 2 frames. */
    uint16_t gate_x, gate_y, gate_w, gate_h;
    uint8_t gate_from, gate_to, gate_open, gate_shut;
    uint8_t grip, oil, tornado, laps, spare;
    char name[16];
} track_ram_t;

extern track_ram_t trk;
#define walls trk.walls_
#define grass trk.grass_
#define path_n trk.n
#define path_x trk.x
#define path_y trk.y
#define path_heading trk.heading
#define path_room_l trk.room_l
#define path_room_r trk.room_r
#define path_speed trk.speed

extern uint8_t current_track; /* 1..NUM_TRACKS */

void track_load(uint8_t id);
void title_load(void);

static inline uint8_t path_next(uint8_t i) { return (uint8_t)(i + 1 == path_n ? 0 : i + 1); }
static inline uint8_t path_prev(uint8_t i) { return (uint8_t)(i == 0 ? path_n - 1 : i - 1); }
static inline uint8_t path_add(uint8_t i, uint8_t k)
{
    uint16_t j = (uint16_t)i + k;
    return (uint8_t)(j >= path_n ? j - path_n : j);
}

extern const uint8_t bit_mask[8];

/* Is pixel (x, y) in a wall? Outside the world counts as wall. */
static inline bool wall_at(int16_t x, int16_t y)
{
    if ((uint16_t)x >= WORLD_W || (uint16_t)y >= WORLD_H)
        return true;
    uint8_t cx = (uint8_t)((uint16_t)x >> 1);
    return walls[(uint16_t)y >> 1][cx >> 3] & bit_mask[cx & 7];
}

static inline bool grass_at(int16_t x, int16_t y)
{
    if ((uint16_t)x >= WORLD_W || (uint16_t)y >= WORLD_H)
        return false;
    uint8_t tx = (uint8_t)((uint16_t)x >> 3);
    return grass[(uint16_t)y >> 3][tx >> 3] & bit_mask[tx & 7];
}

#endif
