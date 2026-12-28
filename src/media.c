#define _GNU_SOURCE
#include "media.h"
#include "config.h"
#include "osd.h"

#include <limits.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <systemd/sd-bus.h>
#include <time.h>

#define MPRIS_PREFIX         "org.mpris.MediaPlayer2."
#define MPRIS_PATH           "/org/mpris/MediaPlayer2"
#define MPRIS_IFACE          "org.mpris.MediaPlayer2.Player"
#define PROPS_IFACE          "org.freedesktop.DBus.Properties"
#define DBUS_SERVICE         "org.freedesktop.DBus"
#define DBUS_PATH            "/org/freedesktop/DBus"
#define DBUS_IFACE           "org.freedesktop.DBus"
#define SLIDE_SESSION_GAP_MS 450
#define MAX_MPRIS_PLAYERS    16
#define MAX_BUS_NAME_LEN     128
#define MAX_OWNER_LEN        64
#define MAX_TRACK_ID_LEN     128
#define ASYNC_TIMEOUT_US     1000000ULL /* 1s timeout for async queries (never blocks evdev) */

#define MATCH_NAME_OWNER_CHANGED \
    "type='signal',sender='org.freedesktop.DBus',interface='org.freedesktop.DBus'," \
    "member='NameOwnerChanged',arg0namespace='org.mpris.MediaPlayer2'"

#define MATCH_PROPERTIES_CHANGED \
    "type='signal',path='/org/mpris/MediaPlayer2',interface='org.freedesktop.DBus.Properties'," \
    "member='PropertiesChanged',arg0='org.mpris.MediaPlayer2.Player'"

#define MATCH_SEEKED \
    "type='signal',path='/org/mpris/MediaPlayer2',interface='org.mpris.MediaPlayer2.Player'," \
    "member='Seeked'"

enum player_status {
    STATUS_UNKNOWN = 0,
    STATUS_STOPPED,
    STATUS_PAUSED,
    STATUS_PLAYING,
};

struct mpris_player {
    bool in_use;
    bool queried;
    bool can_seek;
    bool is_proxy;
    bool have_pos;
    enum player_status status;
    double rate;
    int64_t pos_us;
    int64_t len_us;
    int64_t pos_at_ms;
    uint64_t last_activity_seq;
    char name[MAX_BUS_NAME_LEN];
    char owner[MAX_OWNER_LEN];
    char track_id[MAX_TRACK_ID_LEN];
    sd_bus_slot *get_all_slot;
    sd_bus_slot *pos_slot;
};

struct media_ctrl {
    bool enabled;
    int seek_range_sec;
    sd_bus *bus;
    sd_bus_slot *match_noc;
    sd_bus_slot *match_props;
    sd_bus_slot *match_seeked;
    sd_bus_slot *list_names_slot;
    struct mpris_player players[MAX_MPRIS_PLAYERS];
    uint64_t activity_seq;
    char slide_player[MAX_BUS_NAME_LEN];
    int64_t last_reconnect_ms;
    int64_t last_seek_ms;
    int64_t slide_delta_us;
};

static struct media_ctrl g_media = {
    .enabled = false,
    .seek_range_sec = TP_SEEK_RANGE_SEC,
    .bus = NULL,
    .match_noc = NULL,
    .match_props = NULL,
    .match_seeked = NULL,
    .list_names_slot = NULL,
    .activity_seq = 0,
    .slide_player = {0},
    .last_reconnect_ms = -TP_BUS_RECONNECT_MS,
    .last_seek_ms = -SLIDE_SESSION_GAP_MS,
    .slide_delta_us = 0,
};

static int64_t monotonic_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000LL);
}

static uint64_t monotonic_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)(ts.tv_nsec / 1000L);
}

static int64_t saturating_add_pos(int64_t base, int64_t delta, int64_t max_len) {
    if (base < 0) base = 0;
    int64_t pos;
    if (delta > 0) {
        pos = (base > INT64_MAX - delta) ? INT64_MAX : (base + delta);
    } else {
        /* base >= 0, so -base never overflows even when delta == INT64_MIN */
        pos = (delta < -base) ? 0 : (base + delta);
    }
    if (pos < 0) pos = 0;
    if (max_len > 0 && pos > max_len) pos = max_len;
    return pos;
}

static int64_t saturating_add_i64(int64_t a, int64_t b) {
    if (b > 0 && a > INT64_MAX - b) return INT64_MAX;
    if (b < 0 && a < INT64_MIN - b) return INT64_MIN;
    return a + b;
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

void media_format_osd(int64_t delta_us, int64_t slide_delta_us,
                      bool have_pos, int64_t pos_us, int64_t track_len_us,
                      int seek_range_sec, struct media_osd_view *out) {
    if (!out) return;
    /* Omarchy OsdModel.js maps "media-next" / "media-previous" to Nerd Font glyphs */
    out->icon = (delta_us >= 0) ? "media-next" : "media-previous";
    out->pct = 0;
    out->text[0] = '\0';

    if (have_pos && track_len_us > 0) {
        if (pos_us < 0) pos_us = 0;
        if (pos_us > track_len_us) pos_us = track_len_us;
        double ratio = (double)pos_us / (double)track_len_us;
        int pct = (int)(ratio * 100.0 + 0.5);
        if (pct < 0) pct = 0;
        if (pct > 100) pct = 100;
        out->pct = pct;
        format_time_us(pos_us, out->text, sizeof(out->text));
        return;
    }

    int range = (seek_range_sec >= 10) ? seek_range_sec : TP_SEEK_RANGE_SEC;
    double delta_sec = (double)slide_delta_us / 1000000.0;
    if (delta_sec > 360000.0) delta_sec = 360000.0;
    if (delta_sec < -360000.0) delta_sec = -360000.0;
    if (delta_sec > -1.0 && delta_sec < 1.0 && slide_delta_us != 0) {
        double tenths = (delta_sec >= 0.0)
            ? (double)((int)(delta_sec * 10.0 + 0.5)) / 10.0
            : -(double)((int)((-delta_sec) * 10.0 + 0.5)) / 10.0;
        if (tenths == 0.0) {
            tenths = (slide_delta_us > 0) ? 0.1 : -0.1;
        }
        snprintf(out->text, sizeof(out->text), "%+.1fs", tenths);
    } else {
        int sec = (delta_sec >= 0.0)
            ? (int)(delta_sec + 0.5)
            : -(int)((-delta_sec) + 0.5);
        snprintf(out->text, sizeof(out->text), "%+ds", sec);
    }

    double pct_f = 50.0 + (delta_sec * 50.0) / (double)range;
    int pct = (pct_f >= 0.0) ? (int)(pct_f + 0.5) : 0;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    out->pct = pct;
}

static void clear_player(struct mpris_player *p) {
    p->get_all_slot = sd_bus_slot_unref(p->get_all_slot);
    p->pos_slot = sd_bus_slot_unref(p->pos_slot);
    memset(p, 0, sizeof(*p));
}

static void drop_bus(void) {
    for (int i = 0; i < MAX_MPRIS_PLAYERS; i++) {
        clear_player(&g_media.players[i]);
    }
    g_media.list_names_slot = sd_bus_slot_unref(g_media.list_names_slot);
    g_media.match_noc = sd_bus_slot_unref(g_media.match_noc);
    g_media.match_props = sd_bus_slot_unref(g_media.match_props);
    g_media.match_seeked = sd_bus_slot_unref(g_media.match_seeked);
    g_media.bus = sd_bus_unref(g_media.bus);
    g_media.slide_player[0] = '\0';
}

static void drive_bus_nonblocking(void) {
    if (!g_media.bus) return;
    for (;;) {
        int r = sd_bus_process(g_media.bus, NULL);
        if (r < 0) {
            drop_bus();
            return;
        }
        if (r == 0) break;
    }
    if (g_media.bus && sd_bus_is_open(g_media.bus) <= 0) {
        drop_bus();
    }
}

static enum player_status parse_status_str(const char *s) {
    if (!s) return STATUS_UNKNOWN;
    if (strcmp(s, "Playing") == 0) return STATUS_PLAYING;
    if (strcmp(s, "Paused") == 0)  return STATUS_PAUSED;
    if (strcmp(s, "Stopped") == 0) return STATUS_STOPPED;
    return STATUS_UNKNOWN;
}

static int64_t player_extrapolated_pos_us(const struct mpris_player *p, int64_t now_ms) {
    if (!p->have_pos) return 0;
    int64_t base = (p->pos_us < 0) ? 0 : p->pos_us;
    if (p->status == STATUS_PLAYING && now_ms > p->pos_at_ms) {
        double rate = (p->rate > 0.0 && p->rate <= 16.0) ? p->rate : 1.0;
        double adv = (double)(now_ms - p->pos_at_ms) * 1000.0 * rate;
        int64_t adv_us = (adv >= (double)INT64_MAX) ? INT64_MAX : (int64_t)adv;
        return saturating_add_pos(base, adv_us, p->len_us);
    }
    if (p->len_us > 0 && base > p->len_us) return p->len_us;
    return base;
}

static struct mpris_player *find_player_by_name(const char *name) {
    if (!name || !name[0]) return NULL;
    for (int i = 0; i < MAX_MPRIS_PLAYERS; i++) {
        if (g_media.players[i].in_use && strcmp(g_media.players[i].name, name) == 0) {
            return &g_media.players[i];
        }
    }
    return NULL;
}

static struct mpris_player *alloc_or_find_player(const char *name) {
    struct mpris_player *existing = find_player_by_name(name);
    if (existing) return existing;

    if (!name || strlen(name) >= MAX_BUS_NAME_LEN) return NULL;
    for (int i = 0; i < MAX_MPRIS_PLAYERS; i++) {
        if (!g_media.players[i].in_use) {
            struct mpris_player *p = &g_media.players[i];
            clear_player(p);
            p->in_use = true;
            p->rate = 1.0;
            p->is_proxy = (strcmp(name, "org.mpris.MediaPlayer2.playerctld") == 0);
            p->last_activity_seq = ++g_media.activity_seq;
            snprintf(p->name, sizeof(p->name), "%s", name);
            return p;
        }
    }
    return NULL;
}

static int player_rank(const struct mpris_player *p) {
    if (!p->in_use || !p->queried || !p->can_seek) return 0;
    int rank = 0;
    switch (p->status) {
    case STATUS_PLAYING: rank = 6; break;
    case STATUS_PAUSED:  rank = 4; break;
    case STATUS_STOPPED: rank = 2; break;
    default:             return 0;
    }
    if (p->is_proxy && rank > 1) rank--;
    return rank;
}

static struct mpris_player *select_best_player(void) {
    struct mpris_player *best = NULL;
    int best_rank = 0;
    for (int i = 0; i < MAX_MPRIS_PLAYERS; i++) {
        struct mpris_player *p = &g_media.players[i];
        int rank = player_rank(p);
        if (rank <= 0) continue;
        if (rank > best_rank ||
            (rank == best_rank && best && p->last_activity_seq > best->last_activity_seq)) {
            best = p;
            best_rank = rank;
        }
    }
    return best;
}

static void query_position_async(struct mpris_player *p);

static int on_get_position_reply(sd_bus_message *m, void *userdata, sd_bus_error *ret_error) {
    (void)ret_error;
    struct mpris_player *p = (struct mpris_player *)userdata;
    p->pos_slot = sd_bus_slot_unref(p->pos_slot);
    if (!p->in_use || sd_bus_message_is_method_error(m, NULL)) {
        return 0;
    }

    char type = 0;
    const char *contents = NULL;
    if (sd_bus_message_peek_type(m, &type, &contents) >= 0 && type == 'v' && contents) {
        if (sd_bus_message_enter_container(m, 'v', contents) >= 0) {
            if (strcmp(contents, "x") == 0) {
                int64_t pos = 0;
                if (sd_bus_message_read(m, "x", &pos) >= 0 && pos >= 0) {
                    p->pos_us = pos;
                    p->pos_at_ms = monotonic_ms();
                    p->have_pos = true;
                }
            } else if (strcmp(contents, "t") == 0) {
                uint64_t pos = 0;
                if (sd_bus_message_read(m, "t", &pos) >= 0) {
                    p->pos_us = (pos > (uint64_t)INT64_MAX) ? INT64_MAX : (int64_t)pos;
                    p->pos_at_ms = monotonic_ms();
                    p->have_pos = true;
                }
            } else {
                (void)sd_bus_message_skip(m, contents);
            }
            (void)sd_bus_message_exit_container(m);
        }
    }
    return 0;
}

static void query_position_async(struct mpris_player *p) {
    if (!g_media.bus || !p->in_use || p->pos_slot != NULL) return;
    int r = sd_bus_call_method_async(
        g_media.bus, &p->pos_slot,
        p->name, MPRIS_PATH, PROPS_IFACE, "Get",
        on_get_position_reply, p,
        "ss", MPRIS_IFACE, "Position");
    if (r < 0) {
        p->pos_slot = NULL;
    }
}

static void parse_metadata_dict(sd_bus_message *m, struct mpris_player *p, bool *track_changed_out) {
    if (sd_bus_message_enter_container(m, 'a', "{sv}") < 0) return;

    int64_t new_len = 0;
    bool saw_len = false;
    while (sd_bus_message_enter_container(m, 'e', "sv") > 0) {
        const char *key = NULL;
        if (sd_bus_message_read(m, "s", &key) < 0 || !key) {
            (void)sd_bus_message_exit_container(m);
            break;
        }

        if (strcmp(key, "mpris:length") == 0) {
            char type = 0;
            const char *contents = NULL;
            if (sd_bus_message_peek_type(m, &type, &contents) >= 0 &&
                type == 'v' && contents &&
                sd_bus_message_enter_container(m, 'v', contents) >= 0) {
                if (strcmp(contents, "x") == 0) {
                    int64_t v = 0;
                    if (sd_bus_message_read(m, "x", &v) >= 0 && v > 0) {
                        new_len = v;
                        saw_len = true;
                    }
                } else if (strcmp(contents, "t") == 0) {
                    uint64_t v = 0;
                    if (sd_bus_message_read(m, "t", &v) >= 0 && v > 0) {
                        new_len = (v > (uint64_t)INT64_MAX) ? INT64_MAX : (int64_t)v;
                        saw_len = true;
                    }
                } else if (strcmp(contents, "i") == 0) {
                    int32_t v = 0;
                    if (sd_bus_message_read(m, "i", &v) >= 0 && v > 0) {
                        new_len = (int64_t)v;
                        saw_len = true;
                    }
                } else if (strcmp(contents, "u") == 0) {
                    uint32_t v = 0;
                    if (sd_bus_message_read(m, "u", &v) >= 0 && v > 0) {
                        new_len = (int64_t)v;
                        saw_len = true;
                    }
                } else {
                    (void)sd_bus_message_skip(m, contents);
                }
                (void)sd_bus_message_exit_container(m);
            } else {
                (void)sd_bus_message_skip(m, "v");
            }
        } else if (strcmp(key, "mpris:trackid") == 0) {
            char type = 0;
            const char *contents = NULL;
            if (sd_bus_message_peek_type(m, &type, &contents) >= 0 &&
                type == 'v' && contents &&
                sd_bus_message_enter_container(m, 'v', contents) >= 0) {
                const char *tid = NULL;
                if ((strcmp(contents, "o") == 0 && sd_bus_message_read(m, "o", &tid) >= 0) ||
                    (strcmp(contents, "s") == 0 && sd_bus_message_read(m, "s", &tid) >= 0)) {
                    if (tid && strcmp(p->track_id, tid) != 0) {
                        snprintf(p->track_id, sizeof(p->track_id), "%s", tid);
                        if (track_changed_out) *track_changed_out = true;
                    }
                } else {
                    (void)sd_bus_message_skip(m, contents);
                }
                (void)sd_bus_message_exit_container(m);
            } else {
                (void)sd_bus_message_skip(m, "v");
            }
        } else {
            (void)sd_bus_message_skip(m, "v");
        }
        (void)sd_bus_message_exit_container(m);
    }
    (void)sd_bus_message_exit_container(m);

    if (saw_len) {
        p->len_us = new_len;
    } else if (track_changed_out && *track_changed_out) {
        p->len_us = 0;
    }
}

static void parse_player_props_dict(sd_bus_message *m, struct mpris_player *p,
                                    int64_t now_ms, bool is_initial) {
    if (sd_bus_message_enter_container(m, 'a', "{sv}") < 0) return;

    if (is_initial) {
        p->can_seek = true; /* Default seekable only if player omits CanSeek */
        p->rate = 1.0;
        p->status = STATUS_UNKNOWN;
    }

    bool need_pos_refresh = false;
    bool bumped = false;

    while (sd_bus_message_enter_container(m, 'e', "sv") > 0) {
        const char *key = NULL;
        if (sd_bus_message_read(m, "s", &key) < 0 || !key) {
            (void)sd_bus_message_exit_container(m);
            break;
        }

        char type = 0;
        const char *contents = NULL;
        if (sd_bus_message_peek_type(m, &type, &contents) < 0 || type != 'v' || !contents) {
            (void)sd_bus_message_skip(m, "v");
            (void)sd_bus_message_exit_container(m);
            continue;
        }

        if (strcmp(key, "PlaybackStatus") == 0 && strcmp(contents, "s") == 0) {
            if (sd_bus_message_enter_container(m, 'v', "s") >= 0) {
                const char *st = NULL;
                if (sd_bus_message_read(m, "s", &st) >= 0) {
                    enum player_status next = parse_status_str(st);
                    if (!is_initial && p->status == STATUS_PLAYING && next != STATUS_PLAYING && p->have_pos) {
                        p->pos_us = player_extrapolated_pos_us(p, now_ms);
                        p->pos_at_ms = now_ms;
                    }
                    if (!is_initial && next != p->status) {
                        need_pos_refresh = true;
                        bumped = true;
                    }
                    p->status = next;
                }
                (void)sd_bus_message_exit_container(m);
            }
        } else if (strcmp(key, "CanSeek") == 0 && strcmp(contents, "b") == 0) {
            if (sd_bus_message_enter_container(m, 'v', "b") >= 0) {
                int val = 1;
                if (sd_bus_message_read(m, "b", &val) >= 0) {
                    p->can_seek = (val != 0);
                }
                (void)sd_bus_message_exit_container(m);
            }
        } else if (strcmp(key, "Position") == 0 &&
                   (strcmp(contents, "x") == 0 || strcmp(contents, "t") == 0)) {
            if (sd_bus_message_enter_container(m, 'v', contents) >= 0) {
                if (strcmp(contents, "x") == 0) {
                    int64_t pos = 0;
                    if (sd_bus_message_read(m, "x", &pos) >= 0 && pos >= 0) {
                        p->pos_us = pos;
                        p->pos_at_ms = now_ms;
                        p->have_pos = true;
                    }
                } else {
                    uint64_t pos = 0;
                    if (sd_bus_message_read(m, "t", &pos) >= 0) {
                        p->pos_us = (pos > (uint64_t)INT64_MAX) ? INT64_MAX : (int64_t)pos;
                        p->pos_at_ms = now_ms;
                        p->have_pos = true;
                    }
                }
                (void)sd_bus_message_exit_container(m);
            }
        } else if (strcmp(key, "Rate") == 0 && strcmp(contents, "d") == 0) {
            if (sd_bus_message_enter_container(m, 'v', "d") >= 0) {
                double rate = 1.0;
                if (sd_bus_message_read(m, "d", &rate) >= 0 && rate > 0.0 && rate <= 16.0) {
                    if (!is_initial && p->status == STATUS_PLAYING && p->have_pos) {
                        p->pos_us = player_extrapolated_pos_us(p, now_ms);
                        p->pos_at_ms = now_ms;
                    }
                    p->rate = rate;
                }
                (void)sd_bus_message_exit_container(m);
            }
        } else if (strcmp(key, "Metadata") == 0 && strcmp(contents, "a{sv}") == 0) {
            if (sd_bus_message_enter_container(m, 'v', "a{sv}") >= 0) {
                bool track_changed = false;
                parse_metadata_dict(m, p, &track_changed);
                if (!is_initial && track_changed) {
                    p->pos_us = 0;
                    p->pos_at_ms = now_ms;
                    need_pos_refresh = true;
                    bumped = true;
                }
                (void)sd_bus_message_exit_container(m);
            }
        } else {
            (void)sd_bus_message_skip(m, "v");
        }
        (void)sd_bus_message_exit_container(m);
    }
    (void)sd_bus_message_exit_container(m);

    if (bumped) {
        p->last_activity_seq = ++g_media.activity_seq;
    }
    if (need_pos_refresh && p->can_seek) {
        query_position_async(p);
    }
}

static int on_get_all_reply(sd_bus_message *m, void *userdata, sd_bus_error *ret_error) {
    (void)ret_error;
    struct mpris_player *p = (struct mpris_player *)userdata;
    p->get_all_slot = sd_bus_slot_unref(p->get_all_slot);
    if (!p->in_use) return 0;

    if (sd_bus_message_is_method_error(m, NULL)) {
        p->queried = false;
        p->can_seek = false;
        p->status = STATUS_UNKNOWN;
        return 0;
    }

    const char *sender = sd_bus_message_get_sender(m);
    if (sender && sender[0] && !p->owner[0]) {
        snprintf(p->owner, sizeof(p->owner), "%s", sender);
    }

    parse_player_props_dict(m, p, monotonic_ms(), true);
    p->queried = true;

    if (p->can_seek && !p->have_pos) {
        query_position_async(p);
    }
    return 0;
}

static void query_player_async(struct mpris_player *p) {
    if (!g_media.bus || !p->in_use) return;
    p->get_all_slot = sd_bus_slot_unref(p->get_all_slot);
    p->pos_slot = sd_bus_slot_unref(p->pos_slot);
    int r = sd_bus_call_method_async(
        g_media.bus, &p->get_all_slot,
        p->name, MPRIS_PATH, PROPS_IFACE, "GetAll",
        on_get_all_reply, p,
        "s", MPRIS_IFACE);
    if (r < 0) {
        p->get_all_slot = NULL;
    }
}

static int on_name_owner_changed(sd_bus_message *m, void *userdata, sd_bus_error *ret_error) {
    (void)userdata;
    (void)ret_error;
    const char *name = NULL, *old_owner = NULL, *new_owner = NULL;
    if (sd_bus_message_read(m, "sss", &name, &old_owner, &new_owner) < 0 || !name) {
        return 0;
    }
    if (strncmp(name, MPRIS_PREFIX, sizeof(MPRIS_PREFIX) - 1) != 0) {
        return 0;
    }

    if (!new_owner || !new_owner[0]) {
        struct mpris_player *p = find_player_by_name(name);
        if (p) {
            if (strcmp(g_media.slide_player, p->name) == 0) {
                g_media.slide_player[0] = '\0';
            }
            clear_player(p);
        }
        return 0;
    }

    struct mpris_player *p = alloc_or_find_player(name);
    if (!p) return 0;

    p->queried = false;
    p->can_seek = false;
    p->have_pos = false;
    p->pos_us = 0;
    p->len_us = 0;
    p->rate = 1.0;
    p->status = STATUS_UNKNOWN;
    p->track_id[0] = '\0';
    p->last_activity_seq = ++g_media.activity_seq;
    snprintf(p->owner, sizeof(p->owner), "%s", new_owner);
    query_player_async(p);
    return 0;
}

static int on_properties_changed(sd_bus_message *m, void *userdata, sd_bus_error *ret_error) {
    (void)userdata;
    (void)ret_error;
    const char *sender = sd_bus_message_get_sender(m);
    if (!sender || !sender[0]) return 0;

    const char *iface = NULL;
    if (sd_bus_message_read(m, "s", &iface) < 0 || !iface || strcmp(iface, MPRIS_IFACE) != 0) {
        return 0;
    }

    int64_t now_ms = monotonic_ms();
    for (int i = 0; i < MAX_MPRIS_PLAYERS; i++) {
        struct mpris_player *p = &g_media.players[i];
        if (p->in_use && p->owner[0] && strcmp(p->owner, sender) == 0) {
            parse_player_props_dict(m, p, now_ms, false);
            break;
        }
    }
    return 0;
}

static int on_seeked(sd_bus_message *m, void *userdata, sd_bus_error *ret_error) {
    (void)userdata;
    (void)ret_error;
    const char *sender = sd_bus_message_get_sender(m);
    if (!sender || !sender[0]) return 0;

    int64_t pos = 0;
    if (sd_bus_message_read(m, "x", &pos) < 0 || pos < 0) {
        return 0;
    }

    int64_t now_ms = monotonic_ms();
    for (int i = 0; i < MAX_MPRIS_PLAYERS; i++) {
        struct mpris_player *p = &g_media.players[i];
        if (p->in_use && p->owner[0] && strcmp(p->owner, sender) == 0) {
            p->pos_us = pos;
            p->pos_at_ms = now_ms;
            p->have_pos = true;
            p->last_activity_seq = ++g_media.activity_seq;
        }
    }
    return 0;
}

static int on_list_names_reply(sd_bus_message *m, void *userdata, sd_bus_error *ret_error) {
    (void)userdata;
    (void)ret_error;
    g_media.list_names_slot = sd_bus_slot_unref(g_media.list_names_slot);
    if (sd_bus_message_is_method_error(m, NULL)) {
        if (g_media.bus && sd_bus_is_open(g_media.bus) <= 0) {
            drop_bus();
        }
        return 0;
    }

    if (sd_bus_message_enter_container(m, 'a', "s") < 0) return 0;
    const char *name = NULL;
    while (sd_bus_message_read(m, "s", &name) > 0) {
        if (!name) continue;
        if (strncmp(name, MPRIS_PREFIX, sizeof(MPRIS_PREFIX) - 1) != 0) continue;
        if (find_player_by_name(name) != NULL) continue;
        struct mpris_player *p = alloc_or_find_player(name);
        if (p) {
            query_player_async(p);
        }
    }
    (void)sd_bus_message_exit_container(m);
    return 0;
}

static bool open_user_bus(void) {
    if (sd_bus_open_user(&g_media.bus) < 0) {
        g_media.bus = NULL;
        return false;
    }
    (void)sd_bus_set_method_call_timeout(g_media.bus, ASYNC_TIMEOUT_US);

    int r = sd_bus_add_match_async(g_media.bus, &g_media.match_noc,
                                   MATCH_NAME_OWNER_CHANGED, on_name_owner_changed, NULL, NULL);
    if (r >= 0) {
        r = sd_bus_add_match_async(g_media.bus, &g_media.match_props,
                                   MATCH_PROPERTIES_CHANGED, on_properties_changed, NULL, NULL);
    }
    if (r >= 0) {
        r = sd_bus_add_match_async(g_media.bus, &g_media.match_seeked,
                                   MATCH_SEEKED, on_seeked, NULL, NULL);
    }
    if (r >= 0) {
        r = sd_bus_call_method_async(g_media.bus, &g_media.list_names_slot,
                                     DBUS_SERVICE, DBUS_PATH, DBUS_IFACE, "ListNames",
                                     on_list_names_reply, NULL, "");
    }
    if (r < 0) {
        drop_bus();
        return false;
    }

    drive_bus_nonblocking();
    return g_media.bus != NULL;
}

bool media_init(int seek_range_sec) {
    g_media.enabled = true;
    media_set_seek_range(seek_range_sec);
    g_media.last_reconnect_ms = monotonic_ms();
    return open_user_bus();
}

void media_shutdown(void) {
    g_media.enabled = false;
    drop_bus();
}

void media_set_seek_range(int seek_range_sec) {
    g_media.seek_range_sec = (seek_range_sec >= 10 && seek_range_sec <= 600)
                                 ? seek_range_sec
                                 : TP_SEEK_RANGE_SEC;
}

void media_maybe_reconnect(int64_t now_ms) {
    if (!g_media.enabled || g_media.bus) return;
    if ((now_ms - g_media.last_reconnect_ms) < TP_BUS_RECONNECT_MS) return;
    g_media.last_reconnect_ms = now_ms;
    (void)open_user_bus();
}

int media_poll_fd(short *events_out) {
    if (!g_media.enabled || !g_media.bus) return -1;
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

int media_poll_timeout_ms(int64_t now_ms) {
    (void)now_ms;
    if (!g_media.enabled || !g_media.bus) return -1;
    uint64_t deadline_us = UINT64_MAX;
    if (sd_bus_get_timeout(g_media.bus, &deadline_us) < 0) {
        drop_bus();
        return -1;
    }
    if (deadline_us == UINT64_MAX) return -1;
    if (deadline_us == 0) return 0;

    uint64_t cur_us = monotonic_us();
    if (deadline_us <= cur_us) return 0;
    uint64_t diff_ms = (deadline_us - cur_us + 999ULL) / 1000ULL;
    if (diff_ms > (uint64_t)INT_MAX) return INT_MAX;
    return (int)diff_ms;
}

void media_on_poll(short revents, int64_t now_ms) {
    (void)now_ms;
    if (!g_media.enabled || !g_media.bus) return;
    if (revents & (POLLERR | POLLHUP | POLLNVAL)) {
        drop_bus();
        return;
    }
    drive_bus_nonblocking();
}

bool media_has_seekable_player(void) {
    if (!g_media.enabled || !g_media.bus) return false;
    return select_best_player() != NULL;
}

void media_seek(int64_t delta_us, int64_t now_ms) {
    if (!g_media.enabled || delta_us == 0) return;

    media_maybe_reconnect(now_ms);
    if (!g_media.bus) return;

    bool new_slide = (now_ms - g_media.last_seek_ms) > SLIDE_SESSION_GAP_MS;
    struct mpris_player *p = NULL;
    if (!new_slide && g_media.slide_player[0]) {
        struct mpris_player *cur = find_player_by_name(g_media.slide_player);
        if (cur && player_rank(cur) > 0) {
            p = cur;
        }
    }
    if (!p) {
        p = select_best_player();
        new_slide = true;
    }
    if (!p) return;

    if (new_slide) {
        g_media.slide_delta_us = 0;
        snprintf(g_media.slide_player, sizeof(g_media.slide_player), "%s", p->name);
    }

    sd_bus_message *m = NULL;
    int r = sd_bus_message_new_method_call(
        g_media.bus, &m,
        p->name,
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

    /* Queue async Position resync AFTER Seek so D-Bus FIFO ordering returns post-seek pos */
    if (new_slide) {
        query_position_async(p);
    }

    drive_bus_nonblocking();
    if (!g_media.bus || !p->in_use) return;

    g_media.last_seek_ms = now_ms;
    g_media.slide_delta_us = saturating_add_i64(g_media.slide_delta_us, delta_us);

    int64_t est_pos = 0;
    if (p->have_pos) {
        est_pos = saturating_add_pos(player_extrapolated_pos_us(p, now_ms), delta_us, p->len_us);
        p->pos_us = est_pos;
        p->pos_at_ms = now_ms;
    }

    struct media_osd_view view;
    media_format_osd(delta_us, g_media.slide_delta_us,
                     p->have_pos, est_pos, p->len_us,
                     g_media.seek_range_sec, &view);
    osd_show_text(view.icon, view.pct, view.text, now_ms);
}
