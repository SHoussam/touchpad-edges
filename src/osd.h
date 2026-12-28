#ifndef TOUCHPAD_EDGES_OSD_H
#define TOUCHPAD_EDGES_OSD_H

#include <stdbool.h>
#include <stdint.h>

void osd_init(bool enabled);
void osd_set_enabled(bool enabled);
const char *osd_socket_path(void);
void osd_show(const char *icon, int pct, int64_t now_ms);
void osd_show_text(const char *icon, int pct, const char *text, int64_t now_ms);
void osd_media_play_pause(int64_t now_ms);

#endif /* TOUCHPAD_EDGES_OSD_H */
