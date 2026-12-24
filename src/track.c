#include <fcntl.h>
#include <unistd.h>
#include <rp6502.h>
#include "gfx.h"
#include "sfx.h"
#include "track.h"
#include "xram.h"

track_ram_t trk;
uint8_t current_track = 1;
const uint8_t bit_mask[8] = {0x80, 0x40, 0x20, 0x10, 0x08, 0x04, 0x02, 0x01};

/* A read is of 32K at most. */
static void xload(int fd, uint16_t to, uint16_t count)
{
    while (count) {
        int n = read_xram(to, count > 0x4000 ? 0x4000 : count, fd);
        if (n <= 0)
            break;
        to += (uint16_t)n;
        count -= (uint16_t)n;
    }
}

/* The screen is blank until gfx_view(). */
void track_load(uint8_t id)
{
    static char name[] = "ROM:track0.bin";
    current_track = id;
    name[9] = (char)('0' + id);
    sfx_stop_pcm(); /* it would starve */
    gfx_blank();
    int fd = open(name, O_RDONLY);
    if (fd < 0)
        return;
    xload(fd, XRAM_TRACK, sizeof(track_xram_t));
    uint8_t *p = (uint8_t *)&trk;
    uint16_t left = sizeof(trk);
    while (left) {
        int n = read(fd, p, left > 1024 ? 1024 : left);
        if (n <= 0)
            break;
        p += n;
        left -= (uint16_t)n;
    }
    xload(fd, XRAM_MINIMAP, MINIMAP_BYTES);
    close(fd);
}

/* The logo takes the place of what stands over the track, until the next track_load(). */
void title_load(void)
{
    int fd = open("ROM:title.bin", O_RDONLY);
    if (fd < 0)
        return;
    xload(fd, XRAM_OVER_PAL, sizeof(palette_t));
    xload(fd, XRAM_MAP_OVER, MAP_BYTES);
    xload(fd, XRAM_TILES_OVER, TILES_OVER * 32);
    close(fd);
}
