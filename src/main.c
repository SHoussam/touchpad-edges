#define _GNU_SOURCE
#include "audio.h"
#include "brightness.h"
#include "config.h"
#include "evdev_uinput.h"
#include "gesture.h"
#include "osd.h"

#include <errno.h>
#include <limits.h>
#include <linux/input.h>
#include <linux/uinput.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t g_stop = 0;

static void on_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

static int64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000LL);
}

static void cb_forward(const struct input_event *evs, size_t count, void *ctx) {
    int ufd = *(const int *)ctx;
    evdev_write_all(ufd, evs, count * sizeof(struct input_event));
}

static void cb_set_volume(int pct, bool ensure_unmute, int64_t t_ms, void *ctx) {
    (void)ctx;
    audio_set_volume(pct, ensure_unmute, t_ms);
}

static void cb_set_brightness(int pct, int64_t t_ms, void *ctx) {
    (void)ctx;
    bright_set_percent(pct, t_ms);
}

static void cb_toggle_mute(int64_t t_ms, void *ctx) {
    (void)ctx;
    audio_toggle_mute(t_ms);
}

static void cb_play_pause(int64_t t_ms, void *ctx) {
    (void)ctx;
    osd_media_play_pause(t_ms);
}

static int run_hardware_test(int src_fd, const char *dev_path) {
    struct input_absinfo ax = {0}, ay = {0}, aslot = {0};
    (void)ioctl(src_fd, EVIOCGABS(ABS_MT_POSITION_X), &ax);
    (void)ioctl(src_fd, EVIOCGABS(ABS_MT_POSITION_Y), &ay);
    (void)ioctl(src_fd, EVIOCGABS(ABS_MT_SLOT), &aslot);

    double w_mm = (ax.resolution > 0) ? (double)(ax.maximum - ax.minimum) / ax.resolution : 123.0;
    double h_mm = (ay.resolution > 0) ? (double)(ay.maximum - ay.minimum) / ay.resolution : 74.7;

    printf("=== ELAN Touchpad Live Hardware Test (Read-Only, No Grab) ===\n");
    printf("Device     : %s\n", dev_path);
    printf("Grid       : X=%d..%d (%d u/mm, %.1f mm)  Y=%d..%d (%d u/mm, %.1f mm)\n",
           ax.minimum, ax.maximum, ax.resolution, w_mm,
           ay.minimum, ay.maximum, ay.resolution, h_mm);
    printf("Max Fingers: %d simultaneous slots\n", aslot.maximum - aslot.minimum + 1);
    printf("Touch edges/corners/1-5 fingers. Press Ctrl+C to exit.\n\n");
    fflush(stdout);

    struct tp_state st;
    struct tp_callbacks empty_cb = {0};
    tp_state_init(&st, ax.minimum, ax.maximum, ay.minimum, ay.maximum, empty_cb, false);

    struct pollfd pfd = { .fd = src_fd, .events = POLLIN };
    struct input_event evbuf[32];
    int64_t rate_window_start = now_ms();
    int syn_count = 0, last_hz = 0, max_fingers_seen = 0;

    while (!g_stop) {
        int pr = poll(&pfd, 1, 250);
        if (pr < 0) {
            if (errno == EINTR) continue;
            break;
        }
        int64_t t = now_ms();
        if (t - rate_window_start >= 500) {
            last_hz = (int)(((int64_t)syn_count * 1000LL) / (t - rate_window_start));
            syn_count = 0;
            rate_window_start = t;
        }
        if (pr == 0) continue;

        for (;;) {
            ssize_t n = read(src_fd, evbuf, sizeof(evbuf));
            if (n <= 0) break;
            size_t cnt = (size_t)n / sizeof(struct input_event);
            for (size_t i = 0; i < cnt; i++) {
                tp_track_mt_event(&st, &evbuf[i]);
                if (evbuf[i].type == EV_SYN && evbuf[i].code == SYN_REPORT) {
                    syn_count++;
                    int first = -1;
                    bool palm = false;
                    int active = tp_count_active_slots(&st, &first, &palm);
                    if (active > max_fingers_seen) max_fingers_seen = active;

                    printf("\rFingers:%d (max:%d) | %3d Hz | %s | %s | ",
                           active, max_fingers_seen, last_hz,
                           st.btn_left ? "CLICK" : "touch",
                           palm ? "PALM  " : "finger");
                    if (active > 0 && first >= 0) {
                        enum tp_zone z = tp_classify_zone(&st, st.slot_x[first], st.slot_y[first]);
                        int pct = tp_y_to_percent(&st, (double)st.slot_y[first], 0);
                        printf("Zone:%s | Rail:%3d%% | (%4d,%4d)   ",
                               tp_zone_name(z), pct, st.slot_x[first], st.slot_y[first]);
                    } else {
                        printf("Zone:IDLE       | Rail: --  | (lifted)        ");
                    }
                    fflush(stdout);
                }
            }
        }
    }
    printf("\nDone. Max simultaneous fingers detected: %d\n", max_fingers_seen);
    return 0;
}

int main(int argc, char **argv) {
    bool debug = false;
    bool test_mode = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--debug") == 0) debug = true;
        else if (strcmp(argv[i], "--test") == 0) test_mode = true;
    }

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_signal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);

    char dev_path[PATH_MAX] = {0};
    int src_fd = evdev_find_touchpad(dev_path, sizeof(dev_path));
    if (src_fd < 0) {
        fprintf(stderr, "touchpad-edges: cannot open ELAN0524 touchpad in /dev/input/event*\n");
        return 1;
    }

    if (test_mode) {
        int rc = run_hardware_test(src_fd, dev_path);
        close(src_fd);
        return rc;
    }

    struct input_absinfo abs_x, abs_y;
    if (ioctl(src_fd, EVIOCGABS(ABS_MT_POSITION_X), &abs_x) < 0 ||
        ioctl(src_fd, EVIOCGABS(ABS_MT_POSITION_Y), &abs_y) < 0) {
        perror("EVIOCGABS");
        close(src_fd);
        return 1;
    }

    int ufd = evdev_create_uinput_clone(src_fd);
    if (ufd < 0) {
        close(src_fd);
        return 1;
    }

    (void)audio_init();
    (void)bright_init();
    osd_init();

    usleep(100000);

    if (ioctl(src_fd, EVIOCGRAB, 1) < 0) {
        perror("EVIOCGRAB");
        (void)ioctl(ufd, UI_DEV_DESTROY);
        close(ufd);
        close(src_fd);
        bright_shutdown();
        audio_shutdown();
        return 1;
    }

    struct tp_state st;
    struct tp_callbacks cb = {
        .forward        = cb_forward,
        .set_volume     = cb_set_volume,
        .set_brightness = cb_set_brightness,
        .toggle_mute    = cb_toggle_mute,
        .play_pause     = cb_play_pause,
        .ctx            = &ufd,
    };
    tp_state_init(&st, abs_x.minimum, abs_x.maximum, abs_y.minimum, abs_y.maximum, cb, debug);

    fprintf(stderr,
            "touchpad-edges: active on %s (corner:%dx%d side:%d rail:%.0f..%.0f sock:%s)\n",
            dev_path, st.corner_x, st.corner_y, st.side_edge,
            st.rail_top, st.rail_bot, osd_socket_path());

    struct input_event evbuf[32];

    while (!g_stop) {
        struct pollfd pfds[2];
        nfds_t nfds = 1;
        pfds[0].fd = src_fd;
        pfds[0].events = POLLIN;
        pfds[0].revents = 0;

        short bev = 0;
        int bfd = bright_poll_fd(&bev);
        if (bfd >= 0) {
            pfds[1].fd = bfd;
            pfds[1].events = bev;
            pfds[1].revents = 0;
            nfds = 2;
        }

        int timeout_ms = st.pending_dirty ? TP_UPDATE_MIN_MS : -1;
        int pr = poll(pfds, nfds, timeout_ms);
        if (pr < 0) {
            if (errno == EINTR) continue;
            break;
        }

        if (pr > 0 && (pfds[0].revents & POLLIN)) {
            int64_t t_ms = now_ms();
            for (;;) {
                ssize_t n = read(src_fd, evbuf, sizeof(evbuf));
                if (n > 0) {
                    size_t cnt = (size_t)n / sizeof(struct input_event);
                    for (size_t i = 0; i < cnt; i++) {
                        tp_process_event(&st, &evbuf[i], t_ms);
                    }
                } else {
                    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
                    if (n < 0 && errno == EINTR) continue;
                    g_stop = 1;
                    break;
                }
            }
        }

        if (pr > 0 && (pfds[0].revents & (POLLERR | POLLHUP | POLLNVAL))) {
            break;
        }

        if (nfds == 2 && pfds[1].revents != 0) {
            bright_on_poll(pfds[1].revents);
        }

        if (st.pending_dirty) {
            tp_flush_slider(&st, now_ms(), false);
        }
    }

    (void)ioctl(src_fd, EVIOCGRAB, 0);
    (void)ioctl(ufd, UI_DEV_DESTROY);
    close(ufd);
    close(src_fd);
    bright_shutdown();
    audio_shutdown();

    return 0;
}
