#ifndef HUD_H
#define HUD_H

#include <stdbool.h>
#include <stdint.h>

/* Colours of the text (gfx.c). 0 is see-through. */
enum { C_NONE, C_NAVY, C_WHITE, C_GREY, C_YELLOW, C_ORANGE, C_RED, C_GREEN, C_CYAN, C_BLUE, C_PINK, C_PANEL, C_EDGE, C_FADED, C_SILVER, C_BLACK };
#define ON(bg, fg) (uint8_t)((bg) << 4 | (fg))
#define BAR ON(C_NAVY, C_WHITE)

void text(uint8_t x, uint8_t y, const char *s, uint8_t colour);
void text_center(uint8_t y, const char *s, uint8_t colour);
void text_fill(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t glyph, uint8_t colour);
void text_score(uint8_t x, uint8_t y, uint16_t tens, uint8_t colour); /* 6 wide */
void text_box(uint8_t x, uint8_t y, uint8_t w, uint8_t h);
void text_clear(void);
char *put_num(char *p, uint16_t v, uint8_t width, char lead); /* and a NUL after it */
char *put_time(char *p, uint16_t frames);                     /* 1:23.45 */

void hud_start(void); /* draws all of it */
void hud_race(void);  /* each frame, a part of it */
void hud_hearts(uint8_t x, uint8_t y); /* the tries in reserve */
/* A line under the HUD for some frames. The string is kept, not copied. */
void hud_message(const char *s, uint8_t colour, uint8_t frames);

#endif
