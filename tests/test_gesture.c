#include "gesture.h"
#include "runtime_config.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct mock_ctx {
    size_t forwarded_events;
    bool saw_finger_resync;
    int vol_calls, last_vol;
    bool last_unmute;
    int bright_calls, last_bright;
    int seek_calls;
    int64_t total_seek_us;
    int64_t last_seek_us;
    bool media_available;
    int mute_calls;
    int playpause_calls;
};

static void mock_forward(const struct input_event *evs, size_t count, void *ctx) {
    struct mock_ctx *m = (struct mock_ctx *)ctx;
    m->forwarded_events += count;
    for (size_t i = 0; i < count; i++) {
        if (evs[i].type == EV_ABS && evs[i].code == ABS_MT_TOOL_TYPE && evs[i].value == MT_TOOL_FINGER) {
            m->saw_finger_resync = true;
        }
    }
}
static void mock_vol(int pct, bool unmute, int64_t t, void *ctx) {
    (void)t;
    struct mock_ctx *m = (struct mock_ctx *)ctx;
    m->vol_calls++; m->last_vol = pct; m->last_unmute = unmute;
}
static void mock_bright(int pct, int64_t t, void *ctx) {
    (void)t;
    struct mock_ctx *m = (struct mock_ctx *)ctx;
    m->bright_calls++; m->last_bright = pct;
}
static bool mock_can_seek(void *ctx) {
    return ((struct mock_ctx *)ctx)->media_available;
}
static void mock_seek(int64_t delta_us, int64_t t, void *ctx) {
    (void)t;
    struct mock_ctx *m = (struct mock_ctx *)ctx;
    m->seek_calls++;
    m->last_seek_us = delta_us;
    m->total_seek_us += delta_us;
}
static void mock_mute(int64_t t, void *ctx) { (void)t; ((struct mock_ctx *)ctx)->mute_calls++; }
static void mock_pp(int64_t t, void *ctx)   { (void)t; ((struct mock_ctx *)ctx)->playpause_calls++; }

static void send_ev(struct tp_state *st, uint16_t type, uint16_t code, int32_t val, int64_t t) {
    struct input_event ev = { .type = type, .code = code, .value = val };
    tp_process_event(st, &ev, t);
}

static void touch_down(struct tp_state *st, int slot, int tid, int x, int y, int64_t t) {
    send_ev(st, EV_ABS, ABS_MT_SLOT, slot, t);
    send_ev(st, EV_ABS, ABS_MT_TRACKING_ID, tid, t);
    send_ev(st, EV_ABS, ABS_MT_POSITION_X, x, t);
    send_ev(st, EV_ABS, ABS_MT_POSITION_Y, y, t);
    send_ev(st, EV_KEY, BTN_TOUCH, 1, t);
    send_ev(st, EV_SYN, SYN_REPORT, 0, t);
}

static void touch_move(struct tp_state *st, int slot, int x, int y, int64_t t) {
    send_ev(st, EV_ABS, ABS_MT_SLOT, slot, t);
    send_ev(st, EV_ABS, ABS_MT_POSITION_X, x, t);
    send_ev(st, EV_ABS, ABS_MT_POSITION_Y, y, t);
    send_ev(st, EV_SYN, SYN_REPORT, 0, t);
}

static void touch_up(struct tp_state *st, int slot, int64_t t) {
    send_ev(st, EV_ABS, ABS_MT_SLOT, slot, t);
    send_ev(st, EV_ABS, ABS_MT_TRACKING_ID, -1, t);
    send_ev(st, EV_KEY, BTN_TOUCH, 0, t);
    send_ev(st, EV_SYN, SYN_REPORT, 0, t);
}

int main(void) {
    struct mock_ctx m;
    struct tp_state st;
    struct tp_config cfg;
    tp_config_defaults(&cfg);

    struct tp_callbacks cb = {
        .forward = mock_forward, .set_volume = mock_vol,
        .set_brightness = mock_bright, .can_seek_media = mock_can_seek,
        .seek_media = mock_seek, .toggle_mute = mock_mute,
        .play_pause = mock_pp, .ctx = &m,
    };

    /* 1. Center touch passes straight through */
    memset(&m, 0, sizeof(m));
    tp_state_init(&st, 0, 3864, 0, 2347, &cfg, cb, false);
    touch_down(&st, 0, 1, 1900, 1200, 100);
    touch_move(&st, 0, 2000, 1200, 110);
    touch_up(&st, 0, 120);
    assert(m.forwarded_events > 0);
    assert(m.vol_calls == 0 && m.bright_calls == 0 && m.mute_calls == 0 && m.playpause_calls == 0);
    assert(st.mode == TP_MODE_IDLE);

    /* 2. Top-Left quick tap -> Play/Pause (zero forwarded clicks) */
    memset(&m, 0, sizeof(m));
    touch_down(&st, 0, 2, 200, 200, 200);
    touch_up(&st, 0, 280);
    assert(m.playpause_calls == 1);
    assert(m.forwarded_events == 0);

    /* 3. Top-Right quick tap -> Mute (zero forwarded clicks) */
    memset(&m, 0, sizeof(m));
    touch_down(&st, 0, 3, 3700, 200, 400);
    touch_up(&st, 0, 460);
    assert(m.mute_calls == 1);
    assert(m.forwarded_events == 0);

    /* 4. Right edge dynamic 0-100% volume slide (zero forwarded events) */
    memset(&m, 0, sizeof(m));
    touch_down(&st, 0, 4, 3700, 2100, 600);
    touch_move(&st, 0, 3700, 1900, 620);
    touch_move(&st, 0, 3700, 100,  700);
    touch_move(&st, 0, 3700, 100,  730);
    touch_move(&st, 0, 3700, 100,  760);
    touch_move(&st, 0, 3700, 100,  790);
    touch_move(&st, 0, 3700, 100,  820);
    touch_up(&st, 0, 840);
    assert(m.vol_calls >= 2);
    assert(m.last_vol >= 95);
    assert(m.forwarded_events == 0);

    /* 5. Left edge dynamic 1-100% brightness slide (bottom floors at 1%) */
    memset(&m, 0, sizeof(m));
    touch_down(&st, 0, 5, 150, 400, 1000);
    touch_move(&st, 0, 150, 600, 1020);
    for (int k = 0; k < 10; k++) touch_move(&st, 0, 150, 2300, 1050 + k * 20);
    touch_up(&st, 0, 1300);
    assert(m.bright_calls >= 2);
    assert(m.last_bright == 1);
    assert(m.forwarded_events == 0);

    /* 6. Inward escape from left edge -> seamless passthrough */
    memset(&m, 0, sizeof(m));
    touch_down(&st, 0, 6, 150, 1200, 2000);
    touch_move(&st, 0, 350, 1200, 2020);
    touch_up(&st, 0, 2040);
    assert(m.bright_calls == 0);
    assert(m.forwarded_events > 0);
    assert(st.mode == TP_MODE_IDLE);

    /* 7. SYN_DROPPED recovery mid-passthrough emits clean release */
    memset(&m, 0, sizeof(m));
    touch_down(&st, 0, 7, 1900, 1200, 3000);
    size_t before = m.forwarded_events;
    send_ev(&st, EV_SYN, SYN_DROPPED, 0, 3010);
    assert(st.mode == TP_MODE_IDLE);
    assert(m.forwarded_events > before);

    /* 8. Regression: Palm -> Swallowed edge slide -> Center finger MUST resync MT_TOOL_FINGER */
    memset(&m, 0, sizeof(m));
    send_ev(&st, EV_ABS, ABS_MT_SLOT, 0, 3500);
    send_ev(&st, EV_ABS, ABS_MT_TRACKING_ID, 20, 3500);
    send_ev(&st, EV_ABS, ABS_MT_TOOL_TYPE, MT_TOOL_PALM, 3500);
    send_ev(&st, EV_ABS, ABS_MT_POSITION_X, 1900, 3500);
    send_ev(&st, EV_ABS, ABS_MT_POSITION_Y, 1200, 3500);
    send_ev(&st, EV_KEY, BTN_TOUCH, 1, 3500);
    send_ev(&st, EV_SYN, SYN_REPORT, 0, 3500);
    touch_up(&st, 0, 3520);

    send_ev(&st, EV_ABS, ABS_MT_SLOT, 0, 3600);
    send_ev(&st, EV_ABS, ABS_MT_TRACKING_ID, 21, 3600);
    send_ev(&st, EV_ABS, ABS_MT_TOOL_TYPE, MT_TOOL_FINGER, 3600);
    send_ev(&st, EV_ABS, ABS_MT_POSITION_X, 3700, 3600);
    send_ev(&st, EV_ABS, ABS_MT_POSITION_Y, 1800, 3600);
    send_ev(&st, EV_KEY, BTN_TOUCH, 1, 3600);
    send_ev(&st, EV_SYN, SYN_REPORT, 0, 3600);
    touch_move(&st, 0, 3700, 1500, 3620);
    touch_up(&st, 0, 3640);

    m.saw_finger_resync = false;
    touch_down(&st, 0, 22, 1900, 1200, 3700);
    touch_up(&st, 0, 3720);
    assert(m.saw_finger_resync == true);

    /* 9. Regression: Swallowed edge tap -> Edge-inward-escape MUST resync before pending flush */
    touch_down(&st, 0, 23, 3700, 200, 3800);
    touch_up(&st, 0, 3860);
    m.saw_finger_resync = false;
    touch_down(&st, 0, 24, 150, 1200, 3900);
    touch_move(&st, 0, 360, 1200, 3920);
    touch_up(&st, 0, 3940);
    assert(m.saw_finger_resync == true);

    /* 10. Runtime config: disabling a zone passes touches straight through with zero action */
    struct tp_config disabled_cfg;
    tp_config_defaults(&disabled_cfg);
    disabled_cfg.enable_right_edge = false;
    disabled_cfg.enable_top_right  = false;
    tp_state_apply_config(&st, &disabled_cfg);

    memset(&m, 0, sizeof(m));
    touch_down(&st, 0, 25, 3700, 1800, 4000);
    touch_move(&st, 0, 3700, 1200, 4020);
    touch_up(&st, 0, 4040);
    assert(m.vol_calls == 0 && m.bright_calls == 0);
    assert(m.forwarded_events > 0);

    /* 11. Runtime config: swapping actions works dynamically */
    struct tp_config swapped_cfg;
    tp_config_defaults(&swapped_cfg);
    swapped_cfg.right_edge_action = TP_EDGE_BRIGHTNESS;
    swapped_cfg.top_left_action   = TP_CORNER_MUTE;
    tp_state_apply_config(&st, &swapped_cfg);

    memset(&m, 0, sizeof(m));
    touch_down(&st, 0, 26, 200, 200, 4100);
    touch_up(&st, 0, 4150);
    assert(m.mute_calls == 1 && m.playpause_calls == 0);

    memset(&m, 0, sizeof(m));
    touch_down(&st, 0, 27, 3700, 1800, 4200);
    touch_move(&st, 0, 3700, 1200, 4220);
    touch_up(&st, 0, 4240);
    assert(m.bright_calls >= 1 && m.vol_calls == 0);

    /* 12. Runtime config file parser loads shipped config/config.conf cleanly */
    struct tp_config file_cfg;
    assert(tp_config_load_file(&file_cfg, "config/config.conf") == true);
    assert(file_cfg.enable_right_edge == true);
    assert(file_cfg.enable_top_edge == true);
    assert(file_cfg.right_edge_action == TP_EDGE_VOLUME);
    assert(file_cfg.left_edge_action == TP_EDGE_BRIGHTNESS);
    assert(file_cfg.top_edge_action == TP_TOP_EDGE_SEEK);
    assert(file_cfg.top_left_action == TP_CORNER_PLAY_PAUSE);
    assert(file_cfg.top_right_action == TP_CORNER_MUTE);
    assert(file_cfg.seek_range_sec == 90);
    assert(file_cfg.device_vendor == 0 && file_cfg.device_product == 0);
    assert(strcmp(file_cfg.backlight_dev, "auto") == 0);

    /* 13. Top edge horizontal slide seeks forward & backward (zero forwarded events) */
    tp_state_apply_config(&st, &file_cfg);
    memset(&m, 0, sizeof(m));
    m.media_available = true;
    touch_down(&st, 0, 28, 1200, 150, 4400);
    touch_move(&st, 0, 1320, 150, 4420);
    touch_move(&st, 0, 2000, 150, 4450);
    touch_move(&st, 0, 2400, 150, 4480);
    touch_up(&st, 0, 4500);
    assert(m.seek_calls >= 2);
    assert(m.total_seek_us > 0);
    assert(m.forwarded_events == 0);
    assert(st.mode == TP_MODE_IDLE);

    memset(&m, 0, sizeof(m));
    m.media_available = true;
    touch_down(&st, 0, 29, 2400, 150, 4600);
    touch_move(&st, 0, 2250, 150, 4620);
    touch_move(&st, 0, 1600, 150, 4650);
    touch_up(&st, 0, 4670);
    assert(m.seek_calls >= 2);
    assert(m.total_seek_us < 0);
    assert(m.forwarded_events == 0);

    /* 14. Downward escape from top edge -> seamless passthrough */
    memset(&m, 0, sizeof(m));
    m.media_available = true;
    touch_down(&st, 0, 30, 1900, 150, 4700);
    touch_move(&st, 0, 1900, 400, 4720);
    touch_up(&st, 0, 4740);
    assert(m.seek_calls == 0);
    assert(m.forwarded_events > 0);
    assert(st.mode == TP_MODE_IDLE);

    /* 15. Disabling top edge passes touches straight through */
    struct tp_config no_top_cfg = file_cfg;
    no_top_cfg.enable_top_edge = false;
    tp_state_apply_config(&st, &no_top_cfg);
    memset(&m, 0, sizeof(m));
    m.media_available = true;
    touch_down(&st, 0, 31, 1500, 150, 4800);
    touch_move(&st, 0, 2000, 150, 4820);
    touch_up(&st, 0, 4840);
    assert(m.seek_calls == 0);
    assert(m.forwarded_events > 0);

    /* 16. Auto-bypass when no seekable media player is open (zero dead zone, corners intact) */
    tp_state_apply_config(&st, &file_cfg);
    memset(&m, 0, sizeof(m));
    m.media_available = false;
    touch_down(&st, 0, 32, 1200, 150, 4860);
    touch_move(&st, 0, 2200, 150, 4880);
    touch_up(&st, 0, 4900);
    assert(m.seek_calls == 0);
    assert(m.forwarded_events > 0);
    assert(st.mode == TP_MODE_IDLE);

    /* Top-left & top-right corners must still work even when no seekable player is open */
    memset(&m, 0, sizeof(m));
    m.media_available = false;
    touch_down(&st, 0, 33, 200, 200, 4920);
    touch_up(&st, 0, 4950);
    assert(m.playpause_calls == 1 && m.forwarded_events == 0);
    touch_down(&st, 0, 34, 3700, 200, 4960);
    touch_up(&st, 0, 4990);
    assert(m.mute_calls == 1 && m.forwarded_events == 0);

    /* 17. 40,000-frame fuzz stress test under ASan/UBSan (including dynamic media availability) */
    tp_state_apply_config(&st, &file_cfg);
    int64_t t = 5000;
    for (int i = 0; i < 10000; i++) {
        m.media_available = ((i % 2) == 0);
        int x = (i * 997) % 3865;
        int y = (i * 613) % 2348;
        touch_down(&st, 0, 100 + i, x, y, t); t += 10;
        touch_move(&st, 0, (x + 120) % 3865, (y + 200) % 2348, t); t += 16;
        touch_move(&st, 0, x, (y + 400) % 2348, t); t += 16;
        touch_up(&st, 0, t); t += 20;
    }
    assert(st.mode == TP_MODE_IDLE);

    printf("ALL 17 GESTURE & CONFIG TESTS + 40,000-FRAME ASAN/UBSAN STRESS PASSED!\n");
    return 0;
}
