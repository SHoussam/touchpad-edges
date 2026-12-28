#ifndef TOUCHPAD_EDGES_GESTURE_H
#define TOUCHPAD_EDGES_GESTURE_H

#include "config.h"
#include "runtime_config.h"
#include <linux/input.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum tp_zone {
    TP_ZONE_CENTER = 0,
    TP_ZONE_TOP_LEFT,
    TP_ZONE_TOP_RIGHT,
    TP_ZONE_LEFT_EDGE,
    TP_ZONE_RIGHT_EDGE,
    TP_ZONE_TOP_EDGE,
};

enum tp_mode {
    TP_MODE_IDLE = 0,
    TP_MODE_PENDING,
    TP_MODE_PASSTHROUGH,
    TP_MODE_VOL_SLIDE,
    TP_MODE_BRIGHT_SLIDE,
    TP_MODE_SEEK_SLIDE,
};

struct tp_callbacks {
    void (*forward)(const struct input_event *evs, size_t count, void *ctx);
    void (*set_volume)(int pct, bool ensure_unmute, int64_t now_ms, void *ctx);
    void (*set_brightness)(int pct, int64_t now_ms, void *ctx);
    bool (*can_seek_media)(void *ctx);
    void (*seek_media)(int64_t delta_us, int64_t now_ms, void *ctx);
    void (*toggle_mute)(int64_t now_ms, void *ctx);
    void (*play_pause)(int64_t now_ms, void *ctx);
    void *ctx;
};

struct tp_state {
    int min_x, max_x, min_y, max_y;
    int corner_x, corner_y, side_edge, top_edge;
    double rail_top, rail_bot;
    double seek_sec_per_unit;

    struct tp_config cfg;

    int cur_slot;
    int frame_start_slot;
    int pending_start_slot;
    bool uinput_desynced;
    bool slot_active[TP_MAX_SLOTS];
    bool slot_palm[TP_MAX_SLOTS];
    int slot_x[TP_MAX_SLOTS];
    int slot_y[TP_MAX_SLOTS];
    int primary_slot;
    bool btn_left;

    struct input_event frame[TP_FRAME_CAP];
    size_t frame_len;

    struct input_event pending[TP_PENDING_CAP];
    size_t pending_len;

    enum tp_mode mode;
    enum tp_zone start_zone;
    int start_x, start_y;
    int64_t start_ms;
    double smooth_y;
    double smooth_x;
    double seek_anchor_x;

    int last_sent_pct;
    int pending_pct;
    int64_t pending_seek_us;
    bool pending_is_vol;
    bool pending_is_seek;
    bool pending_dirty;
    bool need_unmute;
    int64_t last_send_ms;

    bool debug;
    struct tp_callbacks cb;
};

void tp_state_init(struct tp_state *st, int min_x, int max_x, int min_y, int max_y,
                   const struct tp_config *cfg, struct tp_callbacks cb, bool debug);
void tp_state_apply_config(struct tp_state *st, const struct tp_config *cfg);
void tp_process_event(struct tp_state *st, const struct input_event *ev, int64_t now_ms);
void tp_flush_slider(struct tp_state *st, int64_t now_ms, bool force);

/* Helpers shared with --test hardware visualizer */
enum tp_zone tp_classify_zone(const struct tp_state *st, int x, int y);
const char  *tp_zone_name(enum tp_zone z);
int          tp_y_to_percent(const struct tp_state *st, double y, int min_pct, int max_pct);
int          tp_count_active_slots(const struct tp_state *st, int *first_slot_out, bool *any_palm_out);
void         tp_track_mt_event(struct tp_state *st, const struct input_event *ev);

#endif /* TOUCHPAD_EDGES_GESTURE_H */
