#include "gesture.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void tp_state_init(struct tp_state *st, int min_x, int max_x, int min_y, int max_y,
                   struct tp_callbacks cb, bool debug) {
    memset(st, 0, sizeof(*st));
    st->min_x = min_x;
    st->max_x = max_x;
    st->min_y = min_y;
    st->max_y = max_y;
    st->primary_slot = -1;
    st->last_sent_pct = -1;
    st->debug = debug;
    st->cb = cb;

    int w = max_x - min_x;
    int h = max_y - min_y;
    st->corner_x  = (int)((double)w * TP_CORNER_X_FRAC);
    st->corner_y  = (int)((double)h * TP_CORNER_Y_FRAC);
    st->side_edge = (int)((double)w * TP_SIDE_EDGE_FRAC);
    st->rail_top  = (double)min_y + (double)h * TP_RAIL_MARGIN_FRAC;
    st->rail_bot  = (double)max_y - (double)h * TP_RAIL_MARGIN_FRAC;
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

    if (rx <= st->corner_x && ry <= st->corner_y) return TP_ZONE_TOP_LEFT;
    if (rx >= w - st->corner_x && ry <= st->corner_y) return TP_ZONE_TOP_RIGHT;
    if (rx <= st->side_edge) return TP_ZONE_LEFT_EDGE;
    if (rx >= w - st->side_edge) return TP_ZONE_RIGHT_EDGE;
    return TP_ZONE_CENTER;
}

const char *tp_zone_name(enum tp_zone z) {
    switch (z) {
    case TP_ZONE_TOP_LEFT:   return "TOP_LEFT  ";
    case TP_ZONE_TOP_RIGHT:  return "TOP_RIGHT ";
    case TP_ZONE_LEFT_EDGE:  return "LEFT_EDGE ";
    case TP_ZONE_RIGHT_EDGE: return "RIGHT_EDGE";
    default:                 return "CENTER    ";
    }
}

int tp_y_to_percent(const struct tp_state *st, double y, int min_pct) {
    double span = st->rail_bot - st->rail_top;
    if (span <= 1.0) return min_pct;
    double norm = (st->rail_bot - y) / span;
    if (norm < 0.0) norm = 0.0;
    if (norm > 1.0) norm = 1.0;
    int pct = (int)(norm * 100.0 + 0.5);
    if (pct < min_pct) pct = min_pct;
    if (pct > 100) pct = 100;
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

static void flush_pending(struct tp_state *st) {
    if (st->pending_len > 0) {
        emit_events(st, st->pending, st->pending_len);
        st->pending_len = 0;
    }
}

static bool append_frame_to_pending(struct tp_state *st) {
    if (st->pending_len + st->frame_len > TP_PENDING_CAP) return false;
    memcpy(&st->pending[st->pending_len], st->frame, st->frame_len * sizeof(struct input_event));
    st->pending_len += st->frame_len;
    return true;
}

static void emit_clean_release(struct tp_state *st) {
    /* Synthesize slot lifts + BTN_TOUCH=0 + BTN_LEFT=0 so virtual device never sticks */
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
    st->primary_slot = -1;
    st->btn_left = false;
    st->frame_len = 0;
    st->pending_len = 0;
    st->pending_dirty = false;
    st->mode = TP_MODE_IDLE;
}

void tp_flush_slider(struct tp_state *st, int64_t now_ms, bool force) {
    if (!st->pending_dirty) return;
    if (!force && (now_ms - st->last_send_ms) < TP_UPDATE_MIN_MS) return;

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
            emit_events(st, st->frame, st->frame_len);
            break;
        }
        if (active > 1 || st->btn_left || any_palm || first_slot < 0) {
            st->mode = TP_MODE_PASSTHROUGH;
            emit_events(st, st->frame, st->frame_len);
            break;
        }

        int x = st->slot_x[first_slot];
        int y = st->slot_y[first_slot];
        enum tp_zone z = tp_classify_zone(st, x, y);

        if (z == TP_ZONE_CENTER) {
            st->mode = TP_MODE_PASSTHROUGH;
            emit_events(st, st->frame, st->frame_len);
        } else {
            st->mode = TP_MODE_PENDING;
            st->primary_slot = first_slot;
            st->start_zone = z;
            st->start_x = x;
            st->start_y = y;
            st->start_ms = t_ms;
            st->pending_len = 0;
            if (!append_frame_to_pending(st)) {
                st->mode = TP_MODE_PASSTHROUGH;
                emit_events(st, st->frame, st->frame_len);
            }
        }
        break;
    }

    case TP_MODE_PENDING: {
        if (active > 1 || st->btn_left || any_palm) {
            flush_pending(st);
            emit_events(st, st->frame, st->frame_len);
            st->mode = (active == 0 && !st->btn_left) ? TP_MODE_IDLE : TP_MODE_PASSTHROUGH;
            break;
        }

        if (active == 0) {
            int s = st->primary_slot;
            int dx = (s >= 0) ? (st->slot_x[s] - st->start_x) : 0;
            int dy = (s >= 0) ? (st->slot_y[s] - st->start_y) : 0;
            int64_t dur = t_ms - st->start_ms;

            bool is_quick_tap = (dur <= TP_TAP_MAX_MS &&
                                 abs(dx) <= TP_TAP_MAX_MOVE &&
                                 abs(dy) <= TP_TAP_MAX_MOVE);
            if (is_quick_tap && st->start_zone == TP_ZONE_TOP_LEFT) {
                st->pending_len = 0;
                if (st->debug) fprintf(stderr, "[touchpad-edges] tap -> PLAY/PAUSE\n");
                if (st->cb.play_pause) st->cb.play_pause(t_ms, st->cb.ctx);
            } else if (is_quick_tap && st->start_zone == TP_ZONE_TOP_RIGHT) {
                st->pending_len = 0;
                if (st->debug) fprintf(stderr, "[touchpad-edges] tap -> MUTE\n");
                if (st->cb.toggle_mute) st->cb.toggle_mute(t_ms, st->cb.ctx);
            } else {
                flush_pending(st);
                emit_events(st, st->frame, st->frame_len);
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
            dx >= TP_INWARD_ESCAPE && adx > ady) inward = true;
        if ((st->start_zone == TP_ZONE_RIGHT_EDGE || st->start_zone == TP_ZONE_TOP_RIGHT) &&
            dx <= -TP_INWARD_ESCAPE && adx > ady) inward = true;

        bool dwell_timeout = ((t_ms - st->start_ms) >= TP_PENDING_MAX_MS &&
                              st->start_zone != TP_ZONE_TOP_LEFT &&
                              st->start_zone != TP_ZONE_TOP_RIGHT);

        if (inward || dwell_timeout || !append_frame_to_pending(st)) {
            flush_pending(st);
            emit_events(st, st->frame, st->frame_len);
            st->mode = TP_MODE_PASSTHROUGH;
            break;
        }

        /* Lock into Right Edge Dynamic 0–100% Volume Slider */
        if ((st->start_zone == TP_ZONE_RIGHT_EDGE || st->start_zone == TP_ZONE_TOP_RIGHT) &&
            ady >= TP_SLIDE_START_Y && ady * 100 >= adx * 110) {
            st->pending_len = 0;
            st->mode = TP_MODE_VOL_SLIDE;
            st->smooth_y = (double)cur_y;
            st->last_sent_pct = -1;
            st->need_unmute = true;
            st->pending_is_vol = true;
            st->pending_pct = tp_y_to_percent(st, st->smooth_y, 0);
            st->pending_dirty = true;
            tp_flush_slider(st, t_ms, true);
            break;
        }

        /* Lock into Left Edge Dynamic 1–100% Brightness Slider */
        if ((st->start_zone == TP_ZONE_LEFT_EDGE || st->start_zone == TP_ZONE_TOP_LEFT) &&
            ady >= TP_SLIDE_START_Y && ady * 100 >= adx * 110) {
            st->pending_len = 0;
            st->mode = TP_MODE_BRIGHT_SLIDE;
            st->smooth_y = (double)cur_y;
            st->last_sent_pct = -1;
            st->pending_is_vol = false;
            st->pending_pct = tp_y_to_percent(st, st->smooth_y, 1);
            st->pending_dirty = true;
            tp_flush_slider(st, t_ms, true);
            break;
        }
        break;
    }

    case TP_MODE_VOL_SLIDE:
    case TP_MODE_BRIGHT_SLIDE: {
        if (active == 0) {
            tp_flush_slider(st, t_ms, true);
            st->mode = TP_MODE_IDLE;
            break;
        }
        int s = (st->primary_slot >= 0 && st->slot_active[st->primary_slot])
                    ? st->primary_slot : first_slot;
        if (s < 0) break;

        st->smooth_y = st->smooth_y * (1.0 - TP_EMA_ALPHA) + (double)st->slot_y[s] * TP_EMA_ALPHA;
        int pct = (st->mode == TP_MODE_VOL_SLIDE)
            ? tp_y_to_percent(st, st->smooth_y, 0)
            : tp_y_to_percent(st, st->smooth_y, 1);

        if (pct != st->last_sent_pct) {
            st->pending_pct = pct;
            st->pending_is_vol = (st->mode == TP_MODE_VOL_SLIDE);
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

    tp_track_mt_event(st, ev);

    if (st->frame_len < TP_FRAME_CAP) {
        st->frame[st->frame_len++] = *ev;
    } else if (ev->type == EV_SYN && ev->code == SYN_REPORT) {
        /* Guarantee SYN_REPORT is never lost even if a frame ever hits TP_FRAME_CAP */
        st->frame[TP_FRAME_CAP - 1] = *ev;
    }

    if (ev->type == EV_SYN && ev->code == SYN_REPORT) {
        handle_syn_report(st, now_ms);
    }
}
