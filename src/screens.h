#ifndef SCREENS_H
#define SCREENS_H

#include <stdbool.h>
#include <stdint.h>

/* The screens of text. Each has a start, and a frame that says when it's done with. */
void title_start(void);
enum { TITLE_STAY, TITLE_START, TITLE_QUIT };
uint8_t title_frame(void);       /* TITLE_START: a career at title_track */
extern uint8_t title_track;

void results_start(void);
void results_frame(void);
void shop_start(void);
void shop_show(void); /* again, after the pause menu */
bool shop_frame(void);
void over_start(void);
bool over_frame(void);
void scores_start(int8_t mark);
bool scores_frame(void);

#endif
