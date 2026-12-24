#include <string.h>
#include <unistd.h>
#include "hud.h"
#include "log.h"

void log_str(const char *s)
{
    write(1, s, strlen(s));
}

void log_num(const char *before, uint16_t v)
{
    char buf[6], *p = buf;
    log_str(before);
    put_num(buf, v, 5, ' ');
    while (*p == ' ')
        p++;
    log_str(p);
}

void log_time(uint16_t frames)
{
    char buf[4];
    log_num(" ", frames / 60);
    put_num(buf, frames % 60 * 5 / 3, 2, '0');
    log_str(".");
    log_str(buf);
    log_str("s");
}
