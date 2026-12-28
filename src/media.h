#ifndef TOUCHPAD_EDGES_MEDIA_H
#define TOUCHPAD_EDGES_MEDIA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct media_osd_view {
    const char *icon;
    int pct;
    char text[32];
};

bool media_init(int seek_range_sec);
void media_shutdown(void);
void media_set_seek_range(int seek_range_sec);
void media_maybe_reconnect(int64_t now_ms);
int  media_poll_fd(short *events_out);
int  media_poll_timeout_ms(int64_t now_ms);
void media_on_poll(short revents, int64_t now_ms);
bool media_has_seekable_player(void);
void media_seek(int64_t delta_us, int64_t now_ms);

/* Pure OSD formatting helper (exposed for ASan/UBSan unit tests) */
void media_format_osd(int64_t delta_us, int64_t slide_delta_us,
                      bool have_pos, int64_t pos_us, int64_t track_len_us,
                      int seek_range_sec, struct media_osd_view *out);

#endif /* TOUCHPAD_EDGES_MEDIA_H */
