#include "gesture.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct mock_ctx {
    size_t forwarded_events;
    bool saw_finger_resync;
    int vol_calls, last_vol;
    bool last_unmute;
    int bright_calls, last_bright;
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
    struct tp_callbacks cb = {
        .forward = mock_forward, .set_volume = mock_vol,
        .set_brightness = mock_bright, .toggle_mute = mock_mute,
        .play_pause = mock_pp, .ctx = &m,
    };

    /* 1. Center touch passes straight through */
    memset(&m, 0, sizeof(m));
    tp_state_init(&st, 0, 3864, 0, 2347, cb, false);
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
    touch_move(&st, 0, 3700, 1900, 620); /* commits to vol slide */
    touch_move(&st, 0, 3700, 100,  700); /* slides to top -> ~100% */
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

    /* Edge slide swallows the hardware transition from PALM -> FINGER */
    send_ev(&st, EV_ABS, ABS_MT_SLOT, 0, 3600);
    send_ev(&st, EV_ABS, ABS_MT_TRACKING_ID, 21, 3600);
    send_ev(&st, EV_ABS, ABS_MT_TOOL_TYPE, MT_TOOL_FINGER, 3600);
    send_ev(&st, EV_ABS, ABS_MT_POSITION_X, 3700, 3600);
    send_ev(&st, EV_ABS, ABS_MT_POSITION_Y, 1800, 3600);
    send_ev(&st, EV_KEY, BTN_TOUCH, 1, 3600);
    send_ev(&st, EV_SYN, SYN_REPORT, 0, 3600);
    touch_move(&st, 0, 3700, 1500, 3620);
    touch_up(&st, 0, 3640);

    /* Next center touch sends NO ABS_MT_TOOL_TYPE (hardware thinks it's already FINGER) */
    m.saw_finger_resync = false;
    touch_down(&st, 0, 22, 1900, 1200, 3700);
    touch_up(&st, 0, 3720);
    assert(m.saw_finger_resync == true);

    /* 9. Regression: Swallowed edge tap -> Edge-inward-escape MUST resync before pending flush */
    touch_down(&st, 0, 23, 3700, 200, 3800);
    touch_up(&st, 0, 3860); /* swallowed top-right mute tap -> uinput_desynced = true */
    m.saw_finger_resync = false;
    touch_down(&st, 0, 24, 150, 1200, 3900);  /* enters PENDING on left edge */
    touch_move(&st, 0, 360, 1200, 3920);      /* inward escape -> flushes pending with resync */
    touch_up(&st, 0, 3940);
    assert(m.saw_finger_resync == true);

    /* 10. 40,000-frame fuzz stress test under ASan/UBSan */
    int64_t t = 4000;
    for (int i = 0; i < 10000; i++) {
        int x = (i * 997) % 3865;
        int y = (i * 613) % 2348;
        touch_down(&st, 0, 100 + i, x, y, t); t += 10;
        touch_move(&st, 0, (x + 120) % 3865, (y + 200) % 2348, t); t += 16;
        touch_move(&st, 0, x, (y + 400) % 2348, t); t += 16;
        touch_up(&st, 0, t); t += 20;
    }
    assert(st.mode == TP_MODE_IDLE);

    printf("ALL 10 GESTURE TESTS + 40,000-FRAME ASAN/UBSAN STRESS PASSED!\n");
    return 0;
}
