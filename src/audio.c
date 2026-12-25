#define _GNU_SOURCE
#include "audio.h"
#include "config.h"
#include "osd.h"

#include <pulse/pulseaudio.h>
#include <stddef.h>
#include <time.h>

struct audio_ctrl {
    pa_threaded_mainloop *ml;
    pa_context *ctx;
    bool ready;
    bool refresh_in_flight;
    uint8_t channels;
    bool muted;
    int vol_pct;
    int64_t last_self_write_ms;
    int64_t last_reconnect_ms;
};

static struct audio_ctrl g_audio = {
    .ml = NULL,
    .ctx = NULL,
    .ready = false,
    .refresh_in_flight = false,
    .channels = 2,
    .muted = false,
    .vol_pct = 50,
    .last_self_write_ms = 0,
    .last_reconnect_ms = -TP_PA_RECONNECT_MS,
};

static int64_t monotonic_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000LL);
}

static void pa_sink_info_cb(pa_context *c, const pa_sink_info *i, int eol, void *userdata) {
    (void)c;
    struct audio_ctrl *a = (struct audio_ctrl *)userdata;
    if (eol != 0) {
        a->refresh_in_flight = false;
        return;
    }
    if (!i) return;

    if (i->volume.channels > 0 && i->volume.channels <= PA_CHANNELS_MAX) {
        a->channels = i->volume.channels;
    }
    a->muted = (i->mute != 0);
    pa_volume_t avg = pa_cvolume_avg(&i->volume);
    int pct = (int)(((uint64_t)avg * 100ULL + ((uint64_t)PA_VOLUME_NORM / 2ULL)) / (uint64_t)PA_VOLUME_NORM);
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    a->vol_pct = pct;
}

static void pa_refresh_default_sink(struct audio_ctrl *a) {
    if (!a->ctx || !a->ready || a->refresh_in_flight) return;
    a->refresh_in_flight = true;
    pa_operation *op = pa_context_get_sink_info_by_name(a->ctx, "@DEFAULT_SINK@", pa_sink_info_cb, a);
    if (op) {
        pa_operation_unref(op);
    } else {
        a->refresh_in_flight = false;
    }
}

static void pa_subscribe_cb(pa_context *c, pa_subscription_event_type_t t, uint32_t idx, void *userdata) {
    (void)c;
    (void)idx;
    struct audio_ctrl *a = (struct audio_ctrl *)userdata;
    pa_subscription_event_type_t fac = t & PA_SUBSCRIPTION_EVENT_FACILITY_MASK;
    if (fac == PA_SUBSCRIPTION_EVENT_SERVER) {
        /* Default sink changed (e.g. headphones plugged in): always refresh */
        pa_refresh_default_sink(a);
    } else if (fac == PA_SUBSCRIPTION_EVENT_SINK) {
        /* Skip echo from our own slider updates to avoid 70 Hz round-trip churn */
        if ((monotonic_ms() - a->last_self_write_ms) >= TP_PA_SELF_ECHO_MS) {
            pa_refresh_default_sink(a);
        }
    }
}

static void pa_state_cb(pa_context *c, void *userdata) {
    struct audio_ctrl *a = (struct audio_ctrl *)userdata;
    pa_context_state_t st = pa_context_get_state(c);
    if (st == PA_CONTEXT_READY) {
        a->ready = true;
        a->refresh_in_flight = false;
        pa_context_set_subscribe_callback(c, pa_subscribe_cb, a);
        pa_operation *op = pa_context_subscribe(
            c, (pa_subscription_mask_t)(PA_SUBSCRIPTION_MASK_SINK | PA_SUBSCRIPTION_MASK_SERVER),
            NULL, NULL);
        if (op) pa_operation_unref(op);
        pa_refresh_default_sink(a);
    } else if (st == PA_CONTEXT_FAILED || st == PA_CONTEXT_TERMINATED) {
        a->ready = false;
        a->refresh_in_flight = false;
    }
}

static void audio_connect_locked(struct audio_ctrl *a, int64_t now_ms) {
    if ((now_ms - a->last_reconnect_ms) < TP_PA_RECONNECT_MS) return;
    a->last_reconnect_ms = now_ms;

    if (a->ctx) {
        pa_context_set_state_callback(a->ctx, NULL, NULL);
        pa_context_set_subscribe_callback(a->ctx, NULL, NULL);
        pa_context_disconnect(a->ctx);
        pa_context_unref(a->ctx);
        a->ctx = NULL;
    }
    a->ready = false;
    a->refresh_in_flight = false;

    a->ctx = pa_context_new(pa_threaded_mainloop_get_api(a->ml), "touchpad-edges");
    if (!a->ctx) return;
    pa_context_set_state_callback(a->ctx, pa_state_cb, a);
    if (pa_context_connect(a->ctx, NULL, PA_CONTEXT_NOFAIL, NULL) < 0) {
        pa_context_set_state_callback(a->ctx, NULL, NULL);
        pa_context_unref(a->ctx);
        a->ctx = NULL;
    }
}

static void ensure_connected_locked(struct audio_ctrl *a, int64_t now_ms) {
    if (!a->ctx) {
        audio_connect_locked(a, now_ms);
        return;
    }
    pa_context_state_t st = pa_context_get_state(a->ctx);
    if (st == PA_CONTEXT_FAILED || st == PA_CONTEXT_TERMINATED) {
        audio_connect_locked(a, now_ms);
    }
}

bool audio_init(void) {
    g_audio.ml = pa_threaded_mainloop_new();
    if (!g_audio.ml) return false;
    if (pa_threaded_mainloop_start(g_audio.ml) != 0) {
        pa_threaded_mainloop_free(g_audio.ml);
        g_audio.ml = NULL;
        return false;
    }
    pa_threaded_mainloop_lock(g_audio.ml);
    audio_connect_locked(&g_audio, monotonic_ms());
    pa_threaded_mainloop_unlock(g_audio.ml);
    return true;
}

void audio_shutdown(void) {
    if (!g_audio.ml) return;
    pa_threaded_mainloop_lock(g_audio.ml);
    if (g_audio.ctx) {
        pa_context_set_state_callback(g_audio.ctx, NULL, NULL);
        pa_context_set_subscribe_callback(g_audio.ctx, NULL, NULL);
        pa_context_disconnect(g_audio.ctx);
        pa_context_unref(g_audio.ctx);
        g_audio.ctx = NULL;
    }
    g_audio.ready = false;
    g_audio.refresh_in_flight = false;
    pa_threaded_mainloop_unlock(g_audio.ml);

    pa_threaded_mainloop_stop(g_audio.ml);
    pa_threaded_mainloop_free(g_audio.ml);
    g_audio.ml = NULL;
}

void audio_set_volume(int pct, bool ensure_unmute, int64_t now_ms) {
    if (!g_audio.ml) return;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;

    pa_threaded_mainloop_lock(g_audio.ml);
    ensure_connected_locked(&g_audio, now_ms);
    if (g_audio.ready && g_audio.ctx) {
        g_audio.last_self_write_ms = now_ms;
        if (ensure_unmute && pct > 0 && g_audio.muted) {
            pa_operation *mop = pa_context_set_sink_mute_by_name(g_audio.ctx, "@DEFAULT_SINK@", 0, NULL, NULL);
            if (mop) pa_operation_unref(mop);
            g_audio.muted = false;
        }
        pa_cvolume cv;
        uint8_t ch = (g_audio.channels > 0 && g_audio.channels <= PA_CHANNELS_MAX) ? g_audio.channels : 2;
        pa_volume_t pv = (pa_volume_t)(((uint64_t)pct * (uint64_t)PA_VOLUME_NORM + 50ULL) / 100ULL);
        pa_cvolume_set(&cv, ch, pv);
        pa_operation *vop = pa_context_set_sink_volume_by_name(g_audio.ctx, "@DEFAULT_SINK@", &cv, NULL, NULL);
        if (vop) pa_operation_unref(vop);
        g_audio.vol_pct = pct;
    }
    pa_threaded_mainloop_unlock(g_audio.ml);

    osd_show(pct == 0 ? "volume-muted" : "volume-high", pct, now_ms);
}

void audio_toggle_mute(int64_t now_ms) {
    if (!g_audio.ml) return;
    bool new_muted = false;
    int pct = 0;

    pa_threaded_mainloop_lock(g_audio.ml);
    ensure_connected_locked(&g_audio, now_ms);
    if (g_audio.ready && g_audio.ctx) {
        g_audio.last_self_write_ms = now_ms;
        new_muted = !g_audio.muted;
        g_audio.muted = new_muted;
        pct = g_audio.vol_pct;
        pa_operation *op = pa_context_set_sink_mute_by_name(
            g_audio.ctx, "@DEFAULT_SINK@", new_muted ? 1 : 0, NULL, NULL);
        if (op) pa_operation_unref(op);
    }
    pa_threaded_mainloop_unlock(g_audio.ml);

    osd_show((new_muted || pct == 0) ? "volume-muted" : "volume-high", new_muted ? 0 : pct, now_ms);
}
