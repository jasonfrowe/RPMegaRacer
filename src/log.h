#ifndef LOG_H
#define LOG_H

#include <stdint.h>

/* The test mode's printing: printf() is 4 KB. */
void log_str(const char *s);
void log_num(const char *before, uint16_t v);
void log_time(uint16_t frames);

#endif
