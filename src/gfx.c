#include <rp6502.h>
#include "gfx.h"
#include "race.h"
#include "track.h"
#include "trig.h"
#include "xram.h"

/* The text's colours: see hud.h. */
#define RGB(r, g, b) (uint16_t)((r) | (g) << 6 | (b) << 11 | 0x20)
static const uint16_t txt_palette[16] = {
    0, RGB(2, 2, 6), RGB(31, 31, 31), RGB(18, 19, 22), RGB(31, 27, 8), RGB(31, 17, 4), RGB(30, 6, 6), RGB(10, 28, 10),
    RGB(10, 28, 31), RGB(8, 14, 31), RGB(31, 12, 24), RGB(5, 7, 14), RGB(9, 13, 24), RGB(14, 6, 9), RGB(24, 25, 28), RGB(1, 1, 3),
};

/* What gfx_commit() writes: the start of mode4_asprite_t. */
typedef struct
{
    int16_t transform[6];
    int16_t x_pos_px;
    int16_t y_pos_px;
} car_sprite_t;
/* And of mode5_csprite_t. */
typedef struct
{
    int16_t x, y;
    uint16_t img;
} sprite_t;

static car_sprite_t shown_car[NUM_CARS];
static int16_t shade_x[NUM_CARS], shade_y[NUM_CARS];
static sprite_t low[SPR_LOW], top[SPR_TOP];
static uint8_t low_half_w[SPR_LOW], low_half_h[SPR_LOW], top_half_w[SPR_TOP], top_half_h[SPR_TOP];
static View view;

int16_t scroll_x, scroll_y;
uint8_t car_alt[NUM_CARS];
bool car_hidden[NUM_CARS];
uint8_t watched;

#define OFF_SCREEN 300

static void size_low(uint8_t i, uint8_t n, uint8_t pal, uint8_t wh)
{
    while (n--) {
        mode5_csprite_t s = {OFF_SCREEN, OFF_SCREEN, XRAM_IMG, PAL_ADDR(pal), wh, MODE5_4BPP};
        xram0_write(XRAM_LOW_SPR + i * sizeof(s), &s, sizeof(s));
        low_half_w[i] = (uint8_t)(((wh & 15) + 1) * 2);
        low_half_h[i] = (uint8_t)(((wh >> 4) + 1) * 2);
        i++;
    }
}

static void size_top(uint8_t i, uint8_t n, uint8_t pal, uint8_t wh)
{
    while (n--) {
        mode5_csprite_t s = {OFF_SCREEN, OFF_SCREEN, XRAM_IMG, PAL_ADDR(pal), wh, pal == PAL_MAP ? MODE5_2BPP : MODE5_4BPP};
        xram0_write(XRAM_TOP_SPR + i * sizeof(s), &s, sizeof(s));
        top_half_w[i] = (uint8_t)(((wh & 15) + 1) * 2);
        top_half_h[i] = (uint8_t)(((wh >> 4) + 1) * 2);
        i++;
    }
}

static void tile_config(uint16_t at, uint16_t map, uint16_t pal, uint16_t tiles)
{
    mode2_config_t c = {
        .width_tiles = MAP_W_TILES,
        .height_tiles = MAP_H_TILES,
        .xram_data_ptr = map,
        .xram_palette_ptr = pal,
        .xram_tile_ptr = tiles,
    };
    xram0_write(at, &c, sizeof(c));
}

void gfx_init(void)
{
    gfx_blank();
    xram0_write(XRAM_TXT_PAL, txt_palette, sizeof(txt_palette));

    for (uint8_t i = 0; i < NUM_CARS * 2; i++) {
        mode4_asprite_t s = {
            .transform = {MODE4_AFFINE_ONE, 0, 0, 0, MODE4_AFFINE_ONE, 0},
            .x_pos_px = OFF_SCREEN,
            .y_pos_px = OFF_SCREEN,
            .xram_sprite_ptr = XRAM_CAR_IMG + (i < NUM_CARS ? 0 : (i - NUM_CARS + 1) * sizeof(uint16_t[16][16])),
            .log_size = 4,
        };
        xram0_write(XRAM_CAR_SPR + i * sizeof(s), &s, sizeof(s));
    }
    size_low(LOW_OIL, 3, PAL_ITEM, IMG_OIL_SIZE);
    size_low(LOW_GATE, 1, PAL_AIR, IMG_GATE_SIZE);
    size_low(LOW_PICKUP, 4, PAL_ITEM, IMG_COIN_SIZE);
    size_top(TOP_PUFF, NUM_PUFFS, PAL_FX, IMG_SMOKE_SIZE);
    size_top(TOP_BOOM, 2, PAL_FX, IMG_BOOM_SIZE);
    size_top(TOP_TORNADO, 1, PAL_AIR, IMG_TORNADO_SIZE);
    size_top(TOP_HELI, 1, PAL_AIR, IMG_HELI_SIZE);
    size_top(TOP_COUNT, 1, PAL_COUNT_, IMG_N3_SIZE);
    size_top(TOP_GO, 1, PAL_COUNT_, IMG_GO_SIZE);
    size_top(TOP_MAP, 1, PAL_MAP, MODE5_SIZE(MINIMAP_W, MINIMAP_H));
    size_top(TOP_DOT, NUM_CARS, PAL_DOT, IMG_DOT_SIZE);
    size_top(TOP_ICON, NUM_ICONS, PAL_ITEM, IMG_COIN_SIZE);
    sprites_hide();

    tile_config(XRAM_A_CONFIG, XRAM_MAP_A, XRAM_TRACK_PAL, XRAM_TILES_A);
    tile_config(XRAM_B_CONFIG, XRAM_MAP_B, XRAM_TRACK_PAL, XRAM_TILES_B);
    tile_config(XRAM_OVER_CONFIG, XRAM_MAP_OVER, XRAM_OVER_PAL, XRAM_TILES_OVER);
    mode1_config_t text = {
        .width_chars = TXT_COLS,
        .height_chars = TXT_ROWS,
        .xram_data_ptr = XRAM_TXT,
        .xram_palette_ptr = XRAM_TXT_PAL,
        .xram_font_ptr = 0xFFFF,
    };
    xram0_write(XRAM_TXT_CONFIG, &text, sizeof(text));
}

void gfx_blank(void)
{
    xreg_vga_canvas(CANVAS_320X240); /* turns every plane off */
    view = VIEW_NONE;
}

void gfx_view(View v)
{
    if (v == view)
        return;
    if (view == VIEW_NONE) {
        xreg_vga_mode2(MODE2_8BPP | MODE2_8X8, XRAM_A_CONFIG, 0);
        xreg_vga_mode5(MODE5_CUSTOM, XRAM_LOW_SPR, SPR_LOW, 0);
        xreg_vga_mode2(MODE2_8BPP | MODE2_8X8, XRAM_B_CONFIG, 1);
        xreg_vga_mode4(MODE4_AFFINE_BIT, XRAM_CAR_SPR, NUM_CARS * 2, 1);
        xreg_vga_mode5(MODE5_CUSTOM, XRAM_TOP_SPR, SPR_TOP, 2);
    }
    view = v;
    switch (v) {
    case VIEW_RACE:
        xreg_vga_mode1(MODE1_4BPP | MODE1_8X8, XRAM_TXT_CONFIG, 2, 0, 16);
        xreg_vga_mode2(MODE2_4BPP | MODE2_8X8, XRAM_OVER_CONFIG, 2, 16, 240);
        break;
    case VIEW_MESSAGE:
        xreg_vga_mode1(MODE1_4BPP | MODE1_8X8, XRAM_TXT_CONFIG, 2, 0, 24);
        xreg_vga_mode2(MODE2_4BPP | MODE2_8X8, XRAM_OVER_CONFIG, 2, 24, 240);
        break;
    case VIEW_TITLE:
        xreg_vga_mode2(MODE2_4BPP | MODE2_8X8, XRAM_OVER_CONFIG, 2, 0, TITLE_TEXT_ROW * 8);
        xreg_vga_mode1(MODE1_4BPP | MODE1_8X8, XRAM_TXT_CONFIG, 2, TITLE_TEXT_ROW * 8, 240);
        break;
    default:
        xreg_vga_mode1(MODE1_4BPP | MODE1_8X8, XRAM_TXT_CONFIG, 2, 0, 240);
        break;
    }
}

static void send_sprites(uint16_t at, const sprite_t *s, uint8_t n)
{
    while (n--) {
        RIA.addr0 = at;
        const uint8_t *p = (const uint8_t *)s;
        RIA.rw0 = p[0];
        RIA.rw0 = p[1];
        RIA.rw0 = p[2];
        RIA.rw0 = p[3];
        RIA.rw0 = p[4];
        RIA.rw0 = p[5];
        s++;
        at += sizeof(mode5_csprite_t);
    }
}

static void send_scroll(uint16_t config, int16_t x, int16_t y)
{
    xram0_poke16(config + offsetof(mode2_config_t, x_pos_px), (uint16_t)x);
    xram0_poke16(config + offsetof(mode2_config_t, y_pos_px), (uint16_t)y);
}

void gfx_commit(void)
{
    /* The track first: it shows from the top of the screen down. */
    RIA.step0 = 1;
    send_scroll(XRAM_A_CONFIG, scroll_x, scroll_y);
    send_scroll(XRAM_B_CONFIG, scroll_x, scroll_y);
    if (view == VIEW_TITLE)
        send_scroll(XRAM_OVER_CONFIG, 0, 0);
    else
        send_scroll(XRAM_OVER_CONFIG, scroll_x, scroll_y);

    RIA.step0 = 1;
    uint16_t at = XRAM_CAR_SPR;
    for (uint8_t i = 0; i < NUM_CARS; i++) {
        const uint8_t *p = (const uint8_t *)&shown_car[i];
        RIA.addr0 = at;
        for (uint8_t k = 0; k < sizeof(shown_car[0].transform); k++)
            RIA.rw0 = p[k];
        RIA.rw0 = (uint8_t)shade_x[i];
        RIA.rw0 = (uint8_t)(shade_x[i] >> 8);
        RIA.rw0 = (uint8_t)shade_y[i];
        RIA.rw0 = (uint8_t)(shade_y[i] >> 8);
        RIA.addr0 = at + NUM_CARS * sizeof(mode4_asprite_t);
        for (uint8_t k = 0; k < sizeof(car_sprite_t); k++)
            RIA.rw0 = p[k];
        at += sizeof(mode4_asprite_t);
    }
    send_sprites(XRAM_TOP_SPR, top, SPR_TOP);
    send_sprites(XRAM_LOW_SPR, low, SPR_LOW);
}

void low_put(uint8_t i, int16_t x, int16_t y, uint16_t img)
{
    low[i].x = x + scroll_x - low_half_w[i];
    low[i].y = y + scroll_y - low_half_h[i];
    low[i].img = XRAM_IMG + img;
}

/* These sprites are over the title's logo and text, whose plane they share: there, they're hidden. */
static bool on_title(int16_t x, int16_t y, uint8_t hw, uint8_t hh)
{
    int16_t r = x + 2 * hw, b = y + 2 * hh;
    return (r > 24 && x < 248 && b > 32 && y < 112)    /* the logo */
           || (r > 48 && x < 272 && b > 136 && y < 184) /* PRESS START */
           || b > 224;                                 /* the help */
}

void top_put(uint8_t i, int16_t x, int16_t y, uint16_t img)
{
    x += scroll_x - top_half_w[i];
    y += scroll_y - top_half_h[i];
    if (game_state == STATE_TITLE && on_title(x, y, top_half_w[i], top_half_h[i]))
        y = OFF_SCREEN;
    top[i].x = x;
    top[i].y = y;
    top[i].img = XRAM_IMG + img;
}

void top_at(uint8_t i, int16_t left, int16_t y, uint16_t img)
{
    top[i].x = left;
    top[i].y = y;
    top[i].img = i == TOP_MAP ? XRAM_MINIMAP : XRAM_IMG + img;
}

void low_hide(uint8_t i) { low[i].y = OFF_SCREEN; }
void top_hide(uint8_t i) { top[i].y = OFF_SCREEN; }

void sprites_hide(void)
{
    for (uint8_t i = 0; i < SPR_LOW; i++)
        low_hide(i);
    for (uint8_t i = 0; i < SPR_TOP; i++)
        top_hide(i);
}

void gfx_prepare(void)
{
    /* Centre the car, clamped to the 512x384 world. The HUD hides 16 rows at the top. */
    int16_t sx = 160 - PX(racers[watched].car.x);
    int16_t sy = 128 - PX(racers[watched].car.y);
    if (sx > 0) sx = 0;
    if (sx < 320 - WORLD_W) sx = 320 - WORLD_W;
    if (sy > 16) sy = 16;
    if (view == VIEW_TITLE && sy > 0) sy = 0;
    if (sy < 240 - WORLD_H) sy = 240 - WORLD_H;
    scroll_x = sx;
    scroll_y = sy;

    for (uint8_t i = 0; i < NUM_CARS; i++) {
        const Car *c = &racers[i].car;
        uint8_t a = (uint8_t)(c->heading >> 8);
        int16_t s = (int16_t)SIN(a) << 1;
        int16_t co = (int16_t)COS(a) << 1;
        car_sprite_t *d = &shown_car[i];
        d->transform[0] = co;
        d->transform[1] = -s;
        d->transform[2] = TX_LUT[a];
        d->transform[3] = s;
        d->transform[4] = co;
        d->transform[5] = TY_LUT[a];
        int16_t x = PX(c->x) - 8 + sx;
        int16_t y = car_hidden[i] ? OFF_SCREEN : PX(c->y) - 8 + sy;
        d->x_pos_px = x;
        d->y_pos_px = y - car_alt[i];
        shade_x[i] = x + 2 + (car_alt[i] >> 1);
        shade_y[i] = y + 3;
    }
}
