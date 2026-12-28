#include "gesture.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static inline bool right_edge_enabled(const struct tp_config *c) {
    return c->enable_right_edge && c->right_edge_action != TP_EDGE_NONE;
}

static inline bool left_edge_enabled(const struct tp_config *c) {
    return c->enable_left_edge && c->left_edge_action != TP_EDGE_NONE;
}

static inline bool top_left_enabled(const struct tp_config *c) {
    return c->enable_top_left && c->top_left_action != TP_CORNER_NONE;
}

static inline bool top_right_enabled(const struct tp_config *c) {
    return c->enable_top_right && c->top_right_action != TP_CORNER_NONE;
}

static inline bool top_edge_enabled(const struct tp_state *st) {
    if (!st->cfg.enable_top_edge || st->cfg.top_edge_action == TP_TOP_EDGE_NONE) {
        return false;
    }
    if (st->cb.can_seek_media && !st->cb.can_seek_media(st->cb.ctx)) {
        return false;
    }
    return true;
}

void tp_state_apply_config(struct tp_state *st, const struct tp_config *cfg) {
    if (cfg) {
        st->cfg = *cfg;
    } else {
        tp_config_defaults(&st->cfg);
    }

    int w = st->max_x - st->min_x;
    int h = st->max_y - st->min_y;
    st->corner_x  = (int)((double)w * st->cfg.corner_x_frac);
    st->corner_y  = (int)((double)h * st->cfg.corner_y_frac);
    st->side_edge = (int)((double)w * st->cfg.side_edge_frac);
    st->top_edge  = (int)((double)h * st->cfg.top_edge_frac);
    st->rail_top  = (double)st->min_y + (double)h * st->cfg.rail_margin_frac;
    st->rail_bot  = (double)st->max_y - (double)h * st->cfg.rail_margin_frac;

    double rail_w = (double)w * (1.0 - 2.0 * st->cfg.corner_x_frac);
    if (rail_w < 1.0) rail_w = (w > 0) ? (double)w : 1.0;
    st->seek_sec_per_unit = (double)st->cfg.seek_range_sec / rail_w;
}

void tp_state_init(struct tp_state *st, int min_x, int max_x, int min_y, int max_y,
                   const struct tp_config *cfg, struct tp_callbacks cb, bool debug) {
    memset(st, 0, sizeof(*st));
    st->min_x = min_x;
    st->max_x = max_x;
    st->min_y = min_y;
    st->max_y = max_y;
    st->primary_slot = -1;
    st->last_sent_pct = -1;
    st->debug = debug;
    st->cb = cb;

    tp_state_apply_config(st, cfg);
}

int tp_count_active_slots(const struct tp_state *st, int *first_slot_out, bool *any_palm_out) {
    int cnt = 0;
    int first = -1;
    bool palm = false;
    for (int i = 0; i < TP_MAX_SLOTS; i++) {
        if (st->slot_active[i]) {
            if (first < 0) first = i;
            if (st->slot_palm[i]) palm = true;
            cnt++;
        }
    }
    if (first_slot_out) *first_slot_out = first;
    if (any_palm_out) *any_palm_out = palm;
    return cnt;
}

enum tp_zone tp_classify_zone(const struct tp_state *st, int x, int y) {
    int rx = x - st->min_x;
    int ry = y - st->min_y;
    int w  = st->max_x - st->min_x;

    if (rx <= st->corner_x && ry <= st->corner_y && top_left_enabled(&st->cfg)) {
        return TP_ZONE_TOP_LEFT;
    }
    if (rx >= w - st->corner_x && ry <= st->corner_y && top_right_enabled(&st->cfg)) {
        return TP_ZONE_TOP_RIGHT;
    }
    if (rx <= st->side_edge && left_edge_enabled(&st->cfg)) {
        return TP_ZONE_LEFT_EDGE;
    }
    if (rx >= w - st->side_edge && right_edge_enabled(&st->cfg)) {
        return TP_ZONE_RIGHT_EDGE;
    }
    if (ry <= st->top_edge && top_edge_enabled(st)) {
        return TP_ZONE_TOP_EDGE;
    }
    return TP_ZONE_CENTER;
}

const char *tp_zone_name(enum tp_zone z) {
    switch (z) {
    case TP_ZONE_TOP_LEFT:   return "TOP_LEFT  ";
    case TP_ZONE_TOP_RIGHT:  return "TOP_RIGHT ";
    case TP_ZONE_LEFT_EDGE:  return "LEFT_EDGE ";
    case TP_ZONE_RIGHT_EDGE: return "RIGHT_EDGE";
    case TP_ZONE_TOP_EDGE:   return "TOP_EDGE  ";
    default:                 return "CENTER    ";
    }
}

int tp_y_to_percent(const struct tp_state *st, double y, int min_pct, int max_pct) {
    if (max_pct < min_pct) max_pct = min_pct;
    double span = st->rail_bot - st->rail_top;
    if (span <= 1.0) return min_pct;
    double norm = (st->rail_bot - y) / span;
    if (norm < 0.0) norm = 0.0;
    if (norm > 1.0) norm = 1.0;
    int pct = (int)((double)min_pct + norm * (double)(max_pct - min_pct) + 0.5);
    if (pct < min_pct) pct = min_pct;
    if (pct > max_pct) pct = max_pct;
    return pct;
}

void tp_track_mt_event(struct tp_state *st, const struct input_event *ev) {
    if (ev->type == EV_ABS) {
        if (ev->code == ABS_MT_SLOT) {
            if (ev->value >= 0 && ev->value < TP_MAX_SLOTS) {
                st->cur_slot = ev->value;
            }
        } else if (ev->code == ABS_MT_TRACKING_ID) {
            int s = st->cur_slot;
            st->slot_active[s] = (ev->value >= 0);
            if (ev->value < 0) st->slot_palm[s] = false;
        } else if (ev->code == ABS_MT_POSITION_X) {
            st->slot_x[st->cur_slot] = ev->value;
        } else if (ev->code == ABS_MT_POSITION_Y) {
            st->slot_y[st->cur_slot] = ev->value;
        } else if (ev->code == ABS_MT_TOOL_TYPE) {
            st->slot_palm[st->cur_slot] = (ev->value == MT_TOOL_PALM);
        }
    } else if (ev->type == EV_KEY && ev->code == BTN_LEFT) {
        st->btn_left = (ev->value != 0);
    }
}

static void emit_events(struct tp_state *st, const struct input_event *evs, size_t cnt) {
    if (cnt > 0 && st->cb.forward) {
        st->cb.forward(evs, cnt, st->cb.ctx);
    }
}

static void emit_synced_stream(struct tp_state *st, bool include_pending) {
    if (!st->uinput_desynced) {
        if (include_pending && st->pending_len > 0) {
            emit_events(st, st->pending, st->pending_len);
            st->pending_len = 0;
        }
        emit_events(st, st->frame, st->frame_len);
        return;
    }

    int start_slot = (include_pending && st->pending_len > 0)
                         ? st->pending_start_slot
                         : st->frame_start_slot;
    struct input_event pre_buf[TP_MAX_SLOTS * 2 + 1];
    size_t pn = 0;
    for (int i = 0; i < TP_MAX_SLOTS; i++) {
        if (!st->slot_active[i]) continue;
        pre_buf[pn++] = (struct input_event){ .type = EV_ABS, .code = ABS_MT_SLOT, .value = i };
        pre_buf[pn++] = (struct input_event){
            .type = EV_ABS, .code = ABS_MT_TOOL_TYPE,
            .value = st->slot_palm[i] ? MT_TOOL_PALM : MT_TOOL_FINGER
        };
    }
    pre_buf[pn++] = (struct input_event){ .type = EV_ABS, .code = ABS_MT_SLOT, .value = start_slot };
    emit_events(st, pre_buf, pn);

    if (include_pending && st->pending_len > 0) {
        emit_events(st, st->pending, st->pending_len);
        st->pending_len = 0;
    }

    size_t body_len = st->frame_len;
    bool has_syn = (body_len > 0 &&
                    st->frame[body_len - 1].type == EV_SYN &&
                    st->frame[body_len - 1].code == SYN_REPORT);
    if (has_syn) body_len--;
    if (body_len > 0) {
        emit_events(st, st->frame, body_len);
    }

    struct input_event sync_buf[TP_MAX_SLOTS * 4 + 2];
    size_t n = 0;
    for (int i = 0; i < TP_MAX_SLOTS; i++) {
        if (!st->slot_active[i]) continue;
        sync_buf[n++] = (struct input_event){ .type = EV_ABS, .code = ABS_MT_SLOT, .value = i };
        sync_buf[n++] = (struct input_event){
            .type = EV_ABS, .code = ABS_MT_TOOL_TYPE,
            .value = st->slot_palm[i] ? MT_TOOL_PALM : MT_TOOL_FINGER
        };
        sync_buf[n++] = (struct input_event){ .type = EV_ABS, .code = ABS_MT_POSITION_X, .value = st->slot_x[i] };
        sync_buf[n++] = (struct input_event){ .type = EV_ABS, .code = ABS_MT_POSITION_Y, .value = st->slot_y[i] };
    }
    sync_buf[n++] = (struct input_event){ .type = EV_ABS, .code = ABS_MT_SLOT, .value = st->cur_slot };
    if (has_syn) {
        sync_buf[n++] = st->frame[st->frame_len - 1];
    }
    emit_events(st, sync_buf, n);
    st->uinput_desynced = false;
}

static bool append_frame_to_pending(struct tp_state *st) {
    if (st->pending_len + st->frame_len > TP_PENDING_CAP) return false;
    memcpy(&st->pending[st->pending_len], st->frame, st->frame_len * sizeof(struct input_event));
    st->pending_len += st->frame_len;
    return true;
}

static void emit_clean_release(struct tp_state *st) {
    struct input_event rel[TP_MAX_SLOTS * 2 + 4];
    size_t n = 0;
    for (int i = 0; i < TP_MAX_SLOTS; i++) {
        if (st->slot_active[i]) {
            rel[n++] = (struct input_event){ .type = EV_ABS, .code = ABS_MT_SLOT, .value = i };
            rel[n++] = (struct input_event){ .type = EV_ABS, .code = ABS_MT_TRACKING_ID, .value = -1 };
        }
    }
    rel[n++] = (struct input_event){ .type = EV_KEY, .code = BTN_TOUCH, .value = 0 };
    rel[n++] = (struct input_event){ .type = EV_KEY, .code = BTN_TOOL_FINGER, .value = 0 };
    if (st->btn_left) {
        rel[n++] = (struct input_event){ .type = EV_KEY, .code = BTN_LEFT, .value = 0 };
    }
    rel[n++] = (struct input_event){ .type = EV_SYN, .code = SYN_REPORT, .value = 0 };
    emit_events(st, rel, n);
}

static void handle_syn_dropped(struct tp_state *st) {
    if (st->mode == TP_MODE_PASSTHROUGH) {
        emit_clean_release(st);
    }
    for (int i = 0; i < TP_MAX_SLOTS; i++) {
        st->slot_active[i] = false;
        st->slot_palm[i] = false;
    }
    st->cur_slot = 0;
    st->frame_start_slot = 0;
    st->pending_start_slot = 0;
    st->uinput_desynced = true;
    st->primary_slot = -1;
    st->btn_left = false;
    st->frame_len = 0;
    st->pending_len = 0;
    st->pending_seek_us = 0;
    st->pending_is_seek = false;
    st->pending_dirty = false;
    st->mode = TP_MODE_IDLE;
}

static void fire_corner_action(struct tp_state *st, enum tp_corner_action act, int64_t t_ms) {
    if (act == TP_CORNER_PLAY_PAUSE) {
        if (st->debug) fprintf(stderr, "[touchpad-edges] tap -> PLAY/PAUSE\n");
        if (st->cb.play_pause) st->cb.play_pause(t_ms, st->cb.ctx);
    } else if (act == TP_CORNER_MUTE) {
        if (st->debug) fprintf(stderr, "[touchpad-edges] tap -> MUTE\n");
        if (st->cb.toggle_mute) st->cb.toggle_mute(t_ms, st->cb.ctx);
    }
}

static void start_edge_slide(struct tp_state *st, enum tp_edge_action act, int cur_y, int64_t t_ms) {
    st->pending_len = 0;
    st->uinput_desynced = true;
    st->smooth_y = (double)cur_y;
    st->last_sent_pct = -1;
    st->pending_is_seek = false;

    if (act == TP_EDGE_VOLUME) {
        st->mode = TP_MODE_VOL_SLIDE;
        st->need_unmute = st->cfg.unmute_on_volume_slide;
        st->pending_is_vol = true;
        st->pending_pct = tp_y_to_percent(st, st->smooth_y, 0, st->cfg.volume_max_pct);
    } else {
        st->mode = TP_MODE_BRIGHT_SLIDE;
        st->need_unmute = false;
        st->pending_is_vol = false;
        st->pending_pct = tp_y_to_percent(st, st->smooth_y, st->cfg.brightness_min_pct, 100);
    }
    st->pending_dirty = true;
    tp_flush_slider(st, t_ms, true);
}

static void start_top_slide(struct tp_state *st, int cur_x, int64_t t_ms) {
    st->pending_len = 0;
    st->uinput_desynced = true;
    st->mode = TP_MODE_SEEK_SLIDE;
    st->smooth_x = (double)cur_x;
    st->seek_anchor_x = (double)st->start_x;
    st->need_unmute = false;
    st->pending_is_vol = false;
    st->pending_is_seek = true;

    double dx_units = st->smooth_x - st->seek_anchor_x;
    int64_t delta_us = (int64_t)(dx_units * st->seek_sec_per_unit * 1000000.0);
    if (delta_us != 0) {
        st->pending_seek_us = delta_us;
        st->seek_anchor_x = st->smooth_x;
        st->pending_dirty = true;
        tp_flush_slider(st, t_ms, true);
    } else {
        st->pending_seek_us = 0;
        st->pending_dirty = false;
    }
}

void tp_flush_slider(struct tp_state *st, int64_t now_ms, bool force) {
    if (!st->pending_dirty) return;
    int64_t min_interval = (int64_t)st->cfg.update_min_ms;
    if (st->pending_is_seek && min_interval < 50) {
        min_interval = 50;
    }
    if (!force && (now_ms - st->last_send_ms) < min_interval) return;

    if (st->pending_is_seek) {
        int64_t delta_us = st->pending_seek_us;
        st->pending_dirty = false;
        st->pending_seek_us = 0;
        if (delta_us == 0) return;

        st->last_send_ms = now_ms;
        if (st->debug) {
            fprintf(stderr, "[touchpad-edges] seek -> %+.2fs\n", (double)delta_us / 1000000.0);
        }
        if (st->cb.seek_media) st->cb.seek_media(delta_us, now_ms, st->cb.ctx);
        return;
    }

    int pct = st->pending_pct;
    st->pending_dirty = false;
    if (pct == st->last_sent_pct && !force) return;

    st->last_sent_pct = pct;
    st->last_send_ms = now_ms;

    if (st->pending_is_vol) {
        if (st->debug) fprintf(stderr, "[touchpad-edges] vol -> %d%%\n", pct);
        if (st->cb.set_volume) st->cb.set_volume(pct, st->need_unmute, now_ms, st->cb.ctx);
        st->need_unmute = false;
    } else {
        if (st->debug) fprintf(stderr, "[touchpad-edges] bright -> %d%%\n", pct);
        if (st->cb.set_brightness) st->cb.set_brightness(pct, now_ms, st->cb.ctx);
    }
}

static void handle_syn_report(struct tp_state *st, int64_t t_ms) {
    int first_slot = -1;
    bool any_palm = false;
    int active = tp_count_active_slots(st, &first_slot, &any_palm);

    switch (st->mode) {
    case TP_MODE_IDLE: {
        if (active == 0) {
            emit_synced_stream(st, false);
            break;
        }
        if (active > 1 || st->btn_left || any_palm || first_slot < 0) {
            st->mode = TP_MODE_PASSTHROUGH;
            emit_synced_stream(st, false);
            break;
        }

        int x = st->slot_x[first_slot];
        int y = st->slot_y[first_slot];
        enum tp_zone z = tp_classify_zone(st, x, y);

        if (z == TP_ZONE_CENTER) {
            st->mode = TP_MODE_PASSTHROUGH;
            emit_synced_stream(st, false);
        } else {
            st->mode = TP_MODE_PENDING;
            st->primary_slot = first_slot;
            st->start_zone = z;
            st->start_x = x;
            st->start_y = y;
            st->start_ms = t_ms;
            st->pending_len = 0;
            st->pending_start_slot = st->frame_start_slot;
            if (!append_frame_to_pending(st)) {
                st->mode = TP_MODE_PASSTHROUGH;
                emit_synced_stream(st, false);
            }
        }
        break;
    }

    case TP_MODE_PENDING: {
        if (active > 1 || st->btn_left || any_palm) {
            emit_synced_stream(st, true);
            st->mode = (active == 0 && !st->btn_left) ? TP_MODE_IDLE : TP_MODE_PASSTHROUGH;
            break;
        }

        if (active == 0) {
            int s = st->primary_slot;
            int dx = (s >= 0) ? (st->slot_x[s] - st->start_x) : 0;
            int dy = (s >= 0) ? (st->slot_y[s] - st->start_y) : 0;
            int64_t dur = t_ms - st->start_ms;

            bool is_quick_tap = (dur <= (int64_t)st->cfg.tap_max_ms &&
                                 abs(dx) <= st->cfg.tap_max_move &&
                                 abs(dy) <= st->cfg.tap_max_move);
            if (is_quick_tap && st->start_zone == TP_ZONE_TOP_LEFT && top_left_enabled(&st->cfg)) {
                st->pending_len = 0;
                st->uinput_desynced = true;
                fire_corner_action(st, st->cfg.top_left_action, t_ms);
            } else if (is_quick_tap && st->start_zone == TP_ZONE_TOP_RIGHT && top_right_enabled(&st->cfg)) {
                st->pending_len = 0;
                st->uinput_desynced = true;
                fire_corner_action(st, st->cfg.top_right_action, t_ms);
            } else {
                emit_synced_stream(st, true);
            }
            st->mode = TP_MODE_IDLE;
            break;
        }

        int s = (st->primary_slot >= 0 && st->slot_active[st->primary_slot])
                    ? st->primary_slot : first_slot;
        int cur_x = st->slot_x[s];
        int cur_y = st->slot_y[s];
        int dx = cur_x - st->start_x;
        int dy = cur_y - st->start_y;
        int adx = abs(dx);
        int ady = abs(dy);

        bool inward = false;
        if ((st->start_zone == TP_ZONE_LEFT_EDGE || st->start_zone == TP_ZONE_TOP_LEFT) &&
            dx >= st->cfg.inward_escape && adx > ady) inward = true;
        if ((st->start_zone == TP_ZONE_RIGHT_EDGE || st->start_zone == TP_ZONE_TOP_RIGHT) &&
            dx <= -st->cfg.inward_escape && adx > ady) inward = true;
        if (st->start_zone == TP_ZONE_TOP_EDGE &&
            dy >= st->cfg.inward_escape && ady > adx) inward = true;

        bool dwell_timeout = ((t_ms - st->start_ms) >= (int64_t)st->cfg.pending_max_ms &&
                              st->start_zone != TP_ZONE_TOP_LEFT &&
                              st->start_zone != TP_ZONE_TOP_RIGHT);

        if (inward || dwell_timeout || !append_frame_to_pending(st)) {
            emit_synced_stream(st, true);
            st->mode = TP_MODE_PASSTHROUGH;
            break;
        }

        /* Lock into Right Edge Slider (if enabled) */
        if ((st->start_zone == TP_ZONE_RIGHT_EDGE || st->start_zone == TP_ZONE_TOP_RIGHT) &&
            right_edge_enabled(&st->cfg) &&
            ady >= st->cfg.slide_start_y && ady * 100 >= adx * 110) {
            start_edge_slide(st, st->cfg.right_edge_action, cur_y, t_ms);
            break;
        }

        /* Lock into Left Edge Slider (if enabled) */
        if ((st->start_zone == TP_ZONE_LEFT_EDGE || st->start_zone == TP_ZONE_TOP_LEFT) &&
            left_edge_enabled(&st->cfg) &&
            ady >= st->cfg.slide_start_y && ady * 100 >= adx * 110) {
            start_edge_slide(st, st->cfg.left_edge_action, cur_y, t_ms);
            break;
        }

        /* Lock into Top Edge Horizontal Media Seek Slider (if enabled) */
        if (st->start_zone == TP_ZONE_TOP_EDGE &&
            top_edge_enabled(st) &&
            adx >= st->cfg.slide_start_y && adx * 100 >= ady * 110) {
            start_top_slide(st, cur_x, t_ms);
            break;
        }
        break;
    }

    case TP_MODE_VOL_SLIDE:
    case TP_MODE_BRIGHT_SLIDE: {
        st->uinput_desynced = true;
        if (active == 0) {
            tp_flush_slider(st, t_ms, true);
            st->mode = TP_MODE_IDLE;
            break;
        }
        int s = (st->primary_slot >= 0 && st->slot_active[st->primary_slot])
                    ? st->primary_slot : first_slot;
        if (s < 0) break;

        double alpha = st->cfg.ema_alpha;
        st->smooth_y = st->smooth_y * (1.0 - alpha) + (double)st->slot_y[s] * alpha;
        int pct = (st->mode == TP_MODE_VOL_SLIDE)
            ? tp_y_to_percent(st, st->smooth_y, 0, st->cfg.volume_max_pct)
            : tp_y_to_percent(st, st->smooth_y, st->cfg.brightness_min_pct, 100);

        if (pct != st->last_sent_pct) {
            st->pending_pct = pct;
            st->pending_is_vol = (st->mode == TP_MODE_VOL_SLIDE);
            st->pending_is_seek = false;
            st->pending_dirty = true;
            tp_flush_slider(st, t_ms, false);
        }
        break;
    }

    case TP_MODE_SEEK_SLIDE: {
        st->uinput_desynced = true;
        if (active == 0) {
            tp_flush_slider(st, t_ms, true);
            st->mode = TP_MODE_IDLE;
            break;
        }
        int s = (st->primary_slot >= 0 && st->slot_active[st->primary_slot])
                    ? st->primary_slot : first_slot;
        if (s < 0) break;

        double alpha = st->cfg.ema_alpha;
        st->smooth_x = st->smooth_x * (1.0 - alpha) + (double)st->slot_x[s] * alpha;
        double dx_units = st->smooth_x - st->seek_anchor_x;
        int64_t delta_us = (int64_t)(dx_units * st->seek_sec_per_unit * 1000000.0);

        if (delta_us >= 100000 || delta_us <= -100000) {
            st->pending_seek_us += delta_us;
            st->seek_anchor_x = st->smooth_x;
            st->pending_is_seek = true;
            st->pending_dirty = true;
            tp_flush_slider(st, t_ms, false);
        }
        break;
    }

    case TP_MODE_PASSTHROUGH: {
        emit_events(st, st->frame, st->frame_len);
        if (active == 0 && !st->btn_left) {
            st->mode = TP_MODE_IDLE;
        }
        break;
    }
    }

    st->frame_len = 0;
}

void tp_process_event(struct tp_state *st, const struct input_event *ev, int64_t now_ms) {
    if (ev->type == EV_SYN && ev->code == SYN_DROPPED) {
        handle_syn_dropped(st);
        return;
    }

    if (st->frame_len == 0) {
        st->frame_start_slot = st->cur_slot;
    }

    tp_track_mt_event(st, ev);

    if (st->frame_len < TP_FRAME_CAP) {
        st->frame[st->frame_len++] = *ev;
    } else if (ev->type == EV_SYN && ev->code == SYN_REPORT) {
        st->frame[TP_FRAME_CAP - 1] = *ev;
    }

    if (ev->type == EV_SYN && ev->code == SYN_REPORT) {
        handle_syn_report(st, now_ms);
    }
}
