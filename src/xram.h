/* RP6502 XRAM Mapping */

#ifndef XRAM_H
#define XRAM_H

#include <rp6502.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "gen/sfx_ids.h"
#include "gen/sprites.h"

/* Snippets from the docs, copied unchanged. */
/* https://picocomputer.github.io/sdk.html#xram-memory-map */

/* RIA Keyboard */

#define KEYBOARD_NO_KEY 0
#define KEYBOARD_NUM_LOCK 1
#define KEYBOARD_CAPS_LOCK 2
#define KEYBOARD_SCROLL_LOCK 3

#define KEYBOARD_PRESSED(keys, code) ((keys)[(code) >> 3] & (1 << ((code) & 7)))

#define xreg_ria_keyboard(...) xreg(0, 0, 0, __VA_ARGS__)

typedef struct
{
    uint8_t keys[32];
} keyboard_t; /* layout */

/* RIA Gamepads */

#define GAMEPAD_PLAYERS 4

#define xreg_ria_gamepad(...) xreg(0, 0, 2, __VA_ARGS__)

typedef struct
{
    uint8_t dpad;
    uint8_t sticks;
    uint8_t btn0;
    uint8_t btn1;
    int8_t lx;
    int8_t ly;
    int8_t rx;
    int8_t ry;
    uint8_t l2;
    uint8_t r2;
} gamepad_player_t;

typedef struct
{
    gamepad_player_t player[GAMEPAD_PLAYERS];
} gamepad_t; /* layout */

/* RIA OPL2 */

#define xreg_ria_opl(...) xreg(0, 1, 1, __VA_ARGS__)

typedef struct
{
    uint8_t reg[256];
} opl_t; /* layout */

/* RIA PSG */

#define PSG_CHANNELS 8

#define PSG_WAVE_SINE 0x00
#define PSG_WAVE_SQUARE 0x10
#define PSG_WAVE_SAWTOOTH 0x20
#define PSG_WAVE_TRIANGLE 0x30
#define PSG_WAVE_NOISE 0x40

#define PSG_GATE 0x01

#define PSG_FREQ_HZ(hz) ((hz) * 3u)
#define PSG_PAN(pan) ((uint8_t)((pan) * 2))

#define xreg_ria_psg(...) xreg(0x0, 0x1, 0x00, __VA_ARGS__)

typedef struct
{
    uint16_t freq;
    uint8_t duty;
    uint8_t attack;
    uint8_t decay;
    uint8_t release_wave;
    uint8_t pan_gate;
    uint8_t reserved;
} psg_channel_t;

typedef struct
{
    psg_channel_t channel[PSG_CHANNELS];
} psg_t; /* layout */

/* VGA Canvas */

#define xreg_vga_canvas(...) xreg(1, 0, 0, __VA_ARGS__)

#define CANVAS_CONSOLE 0
#define CANVAS_320X240 1
#define CANVAS_320X180 2
#define CANVAS_640X480 3
#define CANVAS_640X360 4

/* VGA Mode 1: Character */

#define xreg_vga_mode1(...) xreg(1, 0, 1, 1, __VA_ARGS__)

#define MODE1_1BPP 0x00
#define MODE1_4BPPR 0x01
#define MODE1_4BPP 0x02
#define MODE1_8BPP 0x03
#define MODE1_16BPP 0x04

#define MODE1_8X8 0x00
#define MODE1_8X16 0x08

typedef struct
{
    bool x_wrap;
    bool y_wrap;
    int16_t x_pos_px;
    int16_t y_pos_px;
    int16_t width_chars;
    int16_t height_chars;
    uint16_t xram_data_ptr;
    uint16_t xram_palette_ptr;
    uint16_t xram_font_ptr;
} mode1_config_t; /* layout */

typedef struct
{
    uint8_t glyph_code;
    uint8_t bg_fg_index;
} mode1_4bpp_data_t; /* layout */

/* VGA Mode 2: Tile */

#define xreg_vga_mode2(...) xreg(1, 0, 1, 2, __VA_ARGS__)

#define MODE2_1BPP 0x00
#define MODE2_2BPP 0x01
#define MODE2_4BPP 0x02
#define MODE2_8BPP 0x03

#define MODE2_8X8 0x00
#define MODE2_16X16 0x08

typedef struct
{
    bool x_wrap;
    bool y_wrap;
    int16_t x_pos_px;
    int16_t y_pos_px;
    int16_t width_tiles;
    int16_t height_tiles;
    uint16_t xram_data_ptr;
    uint16_t xram_palette_ptr;
    uint16_t xram_tile_ptr;
} mode2_config_t; /* layout */

/* VGA Mode 4: Sprite */

#define xreg_vga_mode4(...) xreg(1, 0, 1, 4, __VA_ARGS__)

#define MODE4_AFFINE_BIT 0x01

#define MODE4_AFFINE_A00 0
#define MODE4_AFFINE_A01 1
#define MODE4_AFFINE_B0 2
#define MODE4_AFFINE_A10 3
#define MODE4_AFFINE_A11 4
#define MODE4_AFFINE_B1 5
#define MODE4_AFFINE_ONE 0x0100

typedef struct
{
    int16_t transform[6];
    int16_t x_pos_px;
    int16_t y_pos_px;
    uint16_t xram_sprite_ptr;
    uint8_t log_size;
    bool has_opacity_metadata;
} mode4_asprite_t; /* layout */

/* VGA Mode 5: Sprite */

#define xreg_vga_mode5(...) xreg(0x1, 0x0, 0x01, 5, __VA_ARGS__)

#define MODE5_2BPP 0x01
#define MODE5_4BPP 0x02
#define MODE5_CUSTOM 0x38
#define MODE5_SIZE(w, h) (uint8_t)(((((h) / 4) - 1) << 4) | (((w) / 4) - 1))

typedef struct
{
    int16_t x_pos_px;
    int16_t y_pos_px;
    uint16_t xram_sprite_ptr;
    uint16_t palette_ptr;
    uint8_t width_height;
    uint8_t attributes;
} mode5_csprite_t; /* layout */

/* ------------------------------------------------------------------ */
/* RPMegaRacer's XRAM.                                                */
/* ------------------------------------------------------------------ */

#define NUM_CARS 4

/* Text, 8x8 font on the 320x240 canvas: menus, and the HUD in its first rows. */
#define TXT_COLS 40
#define TXT_ROWS 30

/* Tile maps: 64x48 tiles of 8x8. */
#define MAP_W_TILES 64
#define MAP_H_TILES 48
#define MAP_BYTES (MAP_W_TILES * MAP_H_TILES)

/* As in tools/make_tracks.py: the tiles of planes 0 and 1, 8 bits a pixel, and of plane 2, 4 bits. */
#define TILES_A 256
#define TILES_B 224
#define TILES_OVER 160

#define MINIMAP_W 64
#define MINIMAP_H 48
#define MINIMAP_BYTES (MINIMAP_W * MINIMAP_H / 4)

/* The sprites under the cars (plane 0) and over everything (plane 2). gfx.c has their sizes. */
#define SPR_LOW 9
#define SPR_TOP 28

#define SFX_DATA_MAX 1024 /* the sound effects' PSG streams */
#define PCM_BUFFER 1024   /* samples, on their way from the ROM */

typedef struct
{
    uint16_t c[16];
} palette_t;

/* The first part of ROM:trackN.bin, in this order. */
typedef struct
{
    uint16_t pal[256];
    palette_t over_pal; /* from here on, what ROM:title.bin puts in its place */
    uint8_t map_a[MAP_BYTES];
    uint8_t map_b[MAP_BYTES];
    uint8_t map_over[MAP_BYTES];
    uint8_t tiles_a[TILES_A * 64];
    uint8_t tiles_b[TILES_B * 64];
    uint8_t tiles_over[TILES_OVER * 32];
} track_xram_t;

/* images/sprites.bin, by tools/gen_sprites.py */
typedef struct
{
    palette_t pal[PAL_COUNT];
    uint8_t img[SPRITES_BYTES];
} sprites_t;

typedef struct
{
    /* First, so the OPL2 registers start on a page boundary; and the PSG's 64 bytes must stay in one page. */
    opl_t opl;
    psg_t psg;

    keyboard_t keyboard;
    gamepad_t gamepad;
    mode2_config_t a_config;    /* plane 0: the track */
    mode2_config_t b_config;    /* plane 1: the rest of its tiles */
    mode2_config_t over_config; /* plane 2: what cars go under, or the title */
    mode1_config_t txt_config;  /* plane 2: the HUD, or a menu */
    mode4_asprite_t car_spr[NUM_CARS * 2]; /* plane 1: shadows, then cars */
    mode5_csprite_t low_spr[SPR_LOW];
    mode5_csprite_t top_spr[SPR_TOP];
    palette_t txt_pal;
    mode1_4bpp_data_t txt[TXT_ROWS][TXT_COLS];

    /* 16x16 RGB555: the shadow, then a car each. Loaded with the ROM. */
    uint16_t car_img[NUM_CARS + 1][16][16];
    sprites_t sprites;
    uint8_t sfx_data[SFX_DATA_MAX];

    uint8_t minimap[MINIMAP_BYTES];
    uint8_t pcm[PCM_BUFFER];
    track_xram_t track;
} xram_layout_t;

#define XRAM_OPL offsetof(xram_layout_t, opl)
#define XRAM_PSG offsetof(xram_layout_t, psg)
_Static_assert((XRAM_OPL & 0xFF) == 0, "The OPL2 registers must start on a page boundary.");
_Static_assert((XRAM_PSG >> 8) == ((XRAM_PSG + sizeof(psg_t) - 1) >> 8), "The PSG must be in one page.");
_Static_assert(sizeof(xram_layout_t) <= 0xFF00u, "Too much XRAM.");
_Static_assert(SFX_BLOB_SIZE <= SFX_DATA_MAX, "Grow SFX_DATA_MAX.");

#define XRAM_KEYBOARD offsetof(xram_layout_t, keyboard)
#define XRAM_GAMEPAD offsetof(xram_layout_t, gamepad)
#define XRAM_A_CONFIG offsetof(xram_layout_t, a_config)
#define XRAM_B_CONFIG offsetof(xram_layout_t, b_config)
#define XRAM_OVER_CONFIG offsetof(xram_layout_t, over_config)
#define XRAM_TXT_CONFIG offsetof(xram_layout_t, txt_config)
#define XRAM_CAR_SPR offsetof(xram_layout_t, car_spr)
#define XRAM_LOW_SPR offsetof(xram_layout_t, low_spr)
#define XRAM_TOP_SPR offsetof(xram_layout_t, top_spr)
#define XRAM_TXT_PAL offsetof(xram_layout_t, txt_pal)
#define XRAM_TXT offsetof(xram_layout_t, txt)
#define XRAM_CAR_IMG offsetof(xram_layout_t, car_img)
#define XRAM_SPRITES offsetof(xram_layout_t, sprites)
#define XRAM_IMG offsetof(xram_layout_t, sprites.img)
#define XRAM_SFX_DATA offsetof(xram_layout_t, sfx_data)
#define XRAM_MINIMAP offsetof(xram_layout_t, minimap)
#define XRAM_PCM offsetof(xram_layout_t, pcm)
#define XRAM_TRACK offsetof(xram_layout_t, track)
#define XRAM_TRACK_PAL offsetof(xram_layout_t, track.pal)
#define XRAM_OVER_PAL offsetof(xram_layout_t, track.over_pal)
#define XRAM_MAP_A offsetof(xram_layout_t, track.map_a)
#define XRAM_MAP_B offsetof(xram_layout_t, track.map_b)
#define XRAM_MAP_OVER offsetof(xram_layout_t, track.map_over)
#define XRAM_TILES_A offsetof(xram_layout_t, track.tiles_a)
#define XRAM_TILES_B offsetof(xram_layout_t, track.tiles_b)
#define XRAM_TILES_OVER offsetof(xram_layout_t, track.tiles_over)

#define PAL_ADDR(p) (uint16_t)(XRAM_SPRITES + (uint16_t)(p) * sizeof(palette_t))

#endif
