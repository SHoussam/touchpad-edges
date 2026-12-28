#define _GNU_SOURCE
#include "media.h"
#include "config.h"
#include "osd.h"

#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <systemd/sd-bus.h>

#define MPRIS_PREFIX "org.mpris.MediaPlayer2."
#define MPRIS_PATH   "/org/mpris/MediaPlayer2"
#define MPRIS_IFACE  "org.mpris.MediaPlayer2.Player"
#define SLIDE_SESSION_GAP_MS 450

struct media_ctrl {
    sd_bus *bus;
    char player[128];
    int64_t last_reconnect_ms;
    int64_t last_scan_ms;
    int64_t last_seek_ms;
    int64_t slide_delta_us;
    int64_t est_pos_us;
    int64_t track_len_us;
    bool have_pos;
};

static struct media_ctrl g_media = {
    .bus = NULL,
    .player = {0},
    .last_reconnect_ms = -TP_BUS_RECONNECT_MS,
    .last_scan_ms = -TP_BUS_RECONNECT_MS,
    .last_seek_ms = -SLIDE_SESSION_GAP_MS,
    .slide_delta_us = 0,
    .est_pos_us = 0,
    .track_len_us = 0,
    .have_pos = false,
};

static void drop_bus(void) {
    if (g_media.bus) {
        sd_bus_unref(g_media.bus);
        g_media.bus = NULL;
    }
    g_media.player[0] = '\0';
}

static bool query_playback_status(const char *dest, char *out, size_t out_sz) {
    sd_bus_message *reply = NULL;
    int r = sd_bus_get_property(
        g_media.bus, dest, MPRIS_PATH, MPRIS_IFACE,
        "PlaybackStatus", NULL, &reply, "s");
    if (r < 0) {
        sd_bus_message_unref(reply);
        return false;
    }
    const char *status = NULL;
    r = sd_bus_message_read(reply, "s", &status);
    bool ok = (r >= 0 && status != NULL);
    if (ok) {
        snprintf(out, out_sz, "%s", status);
    }
    sd_bus_message_unref(reply);
    return ok;
}

static bool query_can_seek(const char *dest) {
    sd_bus_message *reply = NULL;
    int r = sd_bus_get_property(
        g_media.bus, dest, MPRIS_PATH, MPRIS_IFACE,
        "CanSeek", NULL, &reply, "b");
    if (r < 0) {
        sd_bus_message_unref(reply);
        return true; /* Assume seekable if player omits CanSeek */
    }
    int val = 1;
    if (sd_bus_message_read(reply, "b", &val) < 0) {
        val = 1;
    }
    sd_bus_message_unref(reply);
    return val != 0;
}

static void find_active_player(int64_t now_ms) {
    if (!g_media.bus) return;
    if (g_media.player[0] && (now_ms - g_media.last_scan_ms) < TP_BUS_RECONNECT_MS) {
        return;
    }
    g_media.last_scan_ms = now_ms;
    g_media.player[0] = '\0';

    sd_bus_message *reply = NULL;
    int r = sd_bus_call_method(
        g_media.bus,
        "org.freedesktop.DBus",
        "/org/freedesktop/DBus",
        "org.freedesktop.DBus",
        "ListNames",
        NULL, &reply, "");
    if (r < 0) {
        sd_bus_message_unref(reply);
        return;
    }

    r = sd_bus_message_enter_container(reply, 'a', "s");
    if (r < 0) {
        sd_bus_message_unref(reply);
        return;
    }

    char best_name[128] = {0};
    int best_rank = 0;
    const char *name = NULL;
    while (sd_bus_message_read(reply, "s", &name) > 0) {
        if (!name) continue;
        if (strncmp(name, MPRIS_PREFIX, sizeof(MPRIS_PREFIX) - 1) != 0) continue;
        if (strlen(name) >= sizeof(g_media.player)) continue;

        bool is_proxy = (strcmp(name, "org.mpris.MediaPlayer2.playerctld") == 0);
        char status[32] = {0};
        int rank = 1;
        if (query_playback_status(name, status, sizeof(status))) {
            bool seekable = query_can_seek(name);
            if (strcmp(status, "Playing") == 0) {
                rank = seekable ? 6 : 4;
            } else if (strcmp(status, "Paused") == 0) {
                rank = seekable ? 5 : 3;
            } else {
                rank = seekable ? 2 : 1;
            }
        }
        if (is_proxy && rank > 1) rank--;

        if (rank > best_rank) {
            best_rank = rank;
            snprintf(best_name, sizeof(best_name), "%s", name);
            if (best_rank == 6) break;
        }
    }

    sd_bus_message_exit_container(reply);
    sd_bus_message_unref(reply);

    if (best_name[0]) {
        snprintf(g_media.player, sizeof(g_media.player), "%s", best_name);
    }
}

static void refresh_position_and_length(void) {
    g_media.have_pos = false;
    g_media.est_pos_us = 0;
    g_media.track_len_us = 0;
    if (!g_media.bus || !g_media.player[0]) return;

    sd_bus_message *pos_reply = NULL;
    int r = sd_bus_get_property(
        g_media.bus, g_media.player, MPRIS_PATH, MPRIS_IFACE,
        "Position", NULL, &pos_reply, "x");
    if (r >= 0) {
        int64_t pos = 0;
        if (sd_bus_message_read(pos_reply, "x", &pos) >= 0 && pos >= 0) {
            g_media.est_pos_us = pos;
            g_media.have_pos = true;
        }
    }
    sd_bus_message_unref(pos_reply);
    if (!g_media.have_pos) return;

    sd_bus_message *meta_reply = NULL;
    r = sd_bus_get_property(
        g_media.bus, g_media.player, MPRIS_PATH, MPRIS_IFACE,
        "Metadata", NULL, &meta_reply, "a{sv}");
    if (r >= 0 && sd_bus_message_enter_container(meta_reply, 'a', "{sv}") >= 0) {
        while (sd_bus_message_enter_container(meta_reply, 'e', "sv") > 0) {
            const char *key = NULL;
            if (sd_bus_message_read(meta_reply, "s", &key) >= 0 && key &&
                strcmp(key, "mpris:length") == 0) {
                char type = 0;
                const char *contents = NULL;
                if (sd_bus_message_peek_type(meta_reply, &type, &contents) >= 0 &&
                    type == 'v' && contents) {
                    if (sd_bus_message_enter_container(meta_reply, 'v', contents) >= 0) {
                        if (strcmp(contents, "x") == 0) {
                            int64_t v = 0;
                            if (sd_bus_message_read(meta_reply, "x", &v) >= 0 && v > 0) {
                                g_media.track_len_us = v;
                            }
                        } else if (strcmp(contents, "t") == 0) {
                            uint64_t v = 0;
                            if (sd_bus_message_read(meta_reply, "t", &v) >= 0 && v > 0 && v <= INT64_MAX) {
                                g_media.track_len_us = (int64_t)v;
                            }
                        }
                        sd_bus_message_exit_container(meta_reply);
                    }
                }
            } else {
                (void)sd_bus_message_skip(meta_reply, "v");
            }
            sd_bus_message_exit_container(meta_reply);
        }
        sd_bus_message_exit_container(meta_reply);
    }
    sd_bus_message_unref(meta_reply);
}

static void format_time_us(int64_t us, char *out, size_t out_sz) {
    if (us < 0) us = 0;
    int64_t total_sec = us / 1000000LL;
    int64_t hrs = total_sec / 3600;
    int64_t mins = (total_sec % 3600) / 60;
    int64_t secs = total_sec % 60;
    if (hrs > 0) {
        snprintf(out, out_sz, "%lld:%02lld:%02lld",
                 (long long)hrs, (long long)mins, (long long)secs);
    } else {
        snprintf(out, out_sz, "%lld:%02lld", (long long)mins, (long long)secs);
    }
}

static bool open_user_bus(void) {
    if (sd_bus_open_user(&g_media.bus) < 0) {
        g_media.bus = NULL;
        return false;
    }
    /* Cap synchronous D-Bus queries so a hung player can never stall touchpad input */
    (void)sd_bus_set_method_call_timeout(g_media.bus, 50000);
    return true;
}

bool media_init(void) {
    if (!open_user_bus()) {
        return false;
    }
    find_active_player(0);
    return true;
}

void media_shutdown(void) {
    drop_bus();
}

int media_poll_fd(short *events_out) {
    if (!g_media.bus) return -1;
    int fd = sd_bus_get_fd(g_media.bus);
    if (fd < 0) {
        drop_bus();
        return -1;
    }
    int ev = sd_bus_get_events(g_media.bus);
    if (ev < 0) {
        drop_bus();
        return -1;
    }
    if (events_out) *events_out = (short)ev;
    return fd;
}

void media_on_poll(short revents) {
    if (!g_media.bus) return;
    if (revents & (POLLERR | POLLHUP | POLLNVAL)) {
        drop_bus();
        return;
    }
    for (;;) {
        int r = sd_bus_process(g_media.bus, NULL);
        if (r < 0) {
            drop_bus();
            return;
        }
        if (r == 0) break;
    }
}

void media_seek(int64_t delta_us, int64_t now_ms) {
    if (delta_us == 0) return;

    if (!g_media.bus && (now_ms - g_media.last_reconnect_ms) >= TP_BUS_RECONNECT_MS) {
        g_media.last_reconnect_ms = now_ms;
        (void)open_user_bus();
    }
    if (!g_media.bus) return;

    bool new_slide = (now_ms - g_media.last_seek_ms) > SLIDE_SESSION_GAP_MS;
    if (new_slide) {
        g_media.slide_delta_us = 0;
        g_media.last_scan_ms = -TP_BUS_RECONNECT_MS;
    }
    find_active_player(now_ms);
    if (!g_media.player[0]) return;

    if (new_slide) {
        refresh_position_and_length();
    }

    sd_bus_message *m = NULL;
    int r = sd_bus_message_new_method_call(
        g_media.bus, &m,
        g_media.player,
        MPRIS_PATH,
        MPRIS_IFACE,
        "Seek");
    if (r >= 0) {
        r = sd_bus_message_set_expect_reply(m, 0);
    }
    if (r >= 0) {
        r = sd_bus_message_append(m, "x", delta_us);
    }
    if (r >= 0) {
        r = sd_bus_send(g_media.bus, m, NULL);
    }
    sd_bus_message_unref(m);

    if (r < 0) {
        drop_bus();
        return;
    }

    int pr = sd_bus_process(g_media.bus, NULL);
    if (pr < 0) {
        drop_bus();
        return;
    }

    g_media.last_seek_ms = now_ms;
    g_media.slide_delta_us += delta_us;

    const char *icon = (delta_us >= 0) ? "media-seek-forward" : "media-seek-backward";
    char txt[32];
    if (g_media.have_pos && g_media.track_len_us > 0) {
        int64_t pos = g_media.est_pos_us + delta_us;
        if (pos < 0) pos = 0;
        if (pos > g_media.track_len_us) pos = g_media.track_len_us;
        g_media.est_pos_us = pos;

        int pct = (int)((pos * 100LL) / g_media.track_len_us);
        if (pct < 0) pct = 0;
        if (pct > 100) pct = 100;
        format_time_us(pos, txt, sizeof(txt));
        osd_show_text(icon, pct, txt, now_ms);
    } else {
        int sec = (int)(g_media.slide_delta_us / 1000000LL);
        snprintf(txt, sizeof(txt), "%+ds", sec);
        int pct = 50 + (sec * 50) / 90;
        if (pct < 0) pct = 0;
        if (pct > 100) pct = 100;
        osd_show_text(icon, pct, txt, now_ms);
    }
}
