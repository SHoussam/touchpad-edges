#include "brightness.h"
#include "media.h"
#include "osd.h"

#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static int g_osd_calls = 0;

void osd_init(bool enabled) { (void)enabled; }
void osd_set_enabled(bool enabled) { (void)enabled; }
const char *osd_socket_path(void) { return "mock"; }
void osd_show(const char *icon, int pct, int64_t now_ms) {
    (void)icon; (void)pct; (void)now_ms;
    g_osd_calls++;
}
void osd_show_text(const char *icon, int pct, const char *text, int64_t now_ms) {
    (void)icon; (void)pct; (void)text; (void)now_ms;
    g_osd_calls++;
}
void osd_media_play_pause(int64_t now_ms) { (void)now_ms; }

int main(void) {
    /* 1. Disabled guards: enable_media=false & enable_brightness=false must NEVER connect or show OSD */
    g_osd_calls = 0;
    short ev = 0;
    assert(media_has_seekable_player() == false);
    assert(media_poll_fd(&ev) == -1);
    assert(media_poll_timeout_ms(5000) == -1);
    media_maybe_reconnect(5000);
    assert(media_poll_fd(&ev) == -1);
    media_seek(5000000LL, 5000);
    assert(media_poll_fd(&ev) == -1);
    assert(g_osd_calls == 0);

    assert(bright_poll_fd(&ev) == -1);
    bright_set_percent(50, 5000);
    assert(bright_poll_fd(&ev) == -1);
    assert(g_osd_calls == 0);

    /* 2. Omarchy OSD icon names must match OsdModel.js ("media-next" / "media-previous") */
    struct media_osd_view v;
    media_format_osd(2000000LL, 2000000LL, true, 65000000LL, 130000000LL, 90, &v);
    assert(strcmp(v.icon, "media-next") == 0);
    assert(v.pct == 50);
    assert(strcmp(v.text, "1:05") == 0);

    media_format_osd(-2000000LL, -2000000LL, true, 3661000000LL, 7200000000LL, 90, &v);
    assert(strcmp(v.icon, "media-previous") == 0);
    assert(v.pct == 51);
    assert(strcmp(v.text, "1:01:01") == 0);

    /* 3. Signed int64 overflow safety on INT64_MAX sentinel mpris:length */
    media_format_osd(1000000LL, 1000000LL, true, INT64_MAX, INT64_MAX, 90, &v);
    assert(v.pct == 100);

    media_format_osd(-1000000LL, -1000000LL, true, -5000000LL, 120000000LL, 90, &v);
    assert(v.pct == 0);
    assert(strcmp(v.text, "0:00") == 0);

    /* 4. Fallback OSD formatting: sub-second scrubs never display "+0s", custom range scales bar */
    media_format_osd(500000LL, 500000LL, false, 0, 0, 90, &v);
    assert(strcmp(v.icon, "media-next") == 0);
    assert(strcmp(v.text, "+0.5s") == 0);

    media_format_osd(-700000LL, -700000LL, false, 0, 0, 90, &v);
    assert(strcmp(v.icon, "media-previous") == 0);
    assert(strcmp(v.text, "-0.7s") == 0);

    media_format_osd(-10000LL, -10000LL, false, 0, 0, 90, &v);
    assert(strcmp(v.text, "-0.1s") == 0);

    media_format_osd(15000000LL, 15000000LL, false, 0, 0, 30, &v);
    assert(v.pct == 75);
    assert(strcmp(v.text, "+15s") == 0);

    media_format_osd(-30000000LL, -30000000LL, false, 0, 0, 30, &v);
    assert(v.pct == 0);
    assert(strcmp(v.text, "-30s") == 0);

    /* 5. Extreme delta overflow safety in fallback mode */
    media_format_osd(INT64_MAX, INT64_MAX, false, 0, 0, 90, &v);
    assert(v.pct == 100);
    media_format_osd(INT64_MIN, INT64_MIN, false, 0, 0, 90, &v);
    assert(v.pct == 0);

    printf("ALL 5 MEDIA & BRIGHTNESS GUARD/OSD TESTS PASSED!\n");
    return 0;
}
