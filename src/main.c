#define _GNU_SOURCE
#include "audio.h"
#include "brightness.h"
#include "config.h"
#include "evdev_uinput.h"
#include "gesture.h"
#include "media.h"
#include "osd.h"
#include "runtime_config.h"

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

static volatile sig_atomic_t g_stop   = 0;
static volatile sig_atomic_t g_reload = 0;
static bool g_uinput_failed           = false;

static void on_stop_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

static void on_reload_signal(int sig) {
    (void)sig;
    g_reload = 1;
}

static int64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000LL);
}

static void cb_forward(const struct input_event *evs, size_t count, void *ctx) {
    int ufd = *(const int *)ctx;
    if (!evdev_write_all(ufd, evs, count * sizeof(struct input_event))) {
        /* Fail safe: immediately release EVIOCGRAB so physical touchpad is never stuck */
        g_uinput_failed = true;
        g_stop = 1;
    }
}

static void cb_set_volume(int pct, bool ensure_unmute, int64_t t_ms, void *ctx) {
    (void)ctx;
    audio_set_volume(pct, ensure_unmute, t_ms);
}

static void cb_set_brightness(int pct, int64_t t_ms, void *ctx) {
    (void)ctx;
    bright_set_percent(pct, t_ms);
}

static bool cb_can_seek_media(void *ctx) {
    (void)ctx;
    return media_has_seekable_player();
}

static void cb_seek_media(int64_t delta_us, int64_t t_ms, void *ctx) {
    (void)ctx;
    media_seek(delta_us, t_ms);
}

static void cb_toggle_mute(int64_t t_ms, void *ctx) {
    (void)ctx;
    audio_toggle_mute(t_ms);
}

static void cb_play_pause(int64_t t_ms, void *ctx) {
    (void)ctx;
    osd_media_play_pause(t_ms);
}

static void print_usage(void) {
    printf("Usage: touchpad-edges [OPTIONS]\n"
           "  --config <path>   Load configuration from <path>\n"
           "                    (default: ~/.config/touchpad-edges/config.conf)\n"
           "  --print-config    Print resolved active configuration and exit\n"
           "  --test            Read-only live touchpad hardware & zone monitor\n"
           "  --debug           Log triggered edge/corner actions to stderr\n"
           "  -h, --help        Show this help message\n");
}

static int run_hardware_test(int src_fd, const char *dev_path, const struct tp_config *cfg) {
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
    printf("Zones      : L=%s(%s) R=%s(%s) T=%s(%s) TL=%s(%s) TR=%s(%s)\n",
           cfg->enable_left_edge  ? "on" : "off", tp_edge_action_name(cfg->left_edge_action),
           cfg->enable_right_edge ? "on" : "off", tp_edge_action_name(cfg->right_edge_action),
           cfg->enable_top_edge   ? "on" : "off", tp_top_edge_action_name(cfg->top_edge_action),
           cfg->enable_top_left   ? "on" : "off", tp_corner_action_name(cfg->top_left_action),
           cfg->enable_top_right  ? "on" : "off", tp_corner_action_name(cfg->top_right_action));
    printf("Touch edges/corners/1-5 fingers. Press Ctrl+C to exit.\n\n");
    fflush(stdout);

    struct tp_state st;
    struct tp_callbacks empty_cb = {0};
    tp_state_init(&st, ax.minimum, ax.maximum, ay.minimum, ay.maximum, cfg, empty_cb, false);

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
                        int pct = tp_y_to_percent(&st, (double)st.slot_y[first], 0, 100);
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
    bool print_cfg = false;
    char cfg_path[PATH_MAX] = {0};

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--debug") == 0) {
            debug = true;
        } else if (strcmp(argv[i], "--test") == 0) {
            test_mode = true;
        } else if (strcmp(argv[i], "--print-config") == 0) {
            print_cfg = true;
        } else if (strcmp(argv[i], "--config") == 0 && i + 1 < argc) {
            snprintf(cfg_path, sizeof(cfg_path), "%s", argv[++i]);
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_usage();
            return 0;
        } else {
            fprintf(stderr, "touchpad-edges: unknown option '%s'\n", argv[i]);
            print_usage();
            return 1;
        }
    }

    if (!cfg_path[0]) {
        (void)tp_config_default_path(cfg_path, sizeof(cfg_path));
    }

    struct tp_config cfg;
    bool cfg_loaded = tp_config_load_file(&cfg, cfg_path);

    if (print_cfg) {
        tp_config_print(&cfg, cfg_loaded ? cfg_path : NULL);
        return 0;
    }

    struct sigaction sa_stop;
    memset(&sa_stop, 0, sizeof(sa_stop));
    sa_stop.sa_handler = on_stop_signal;
    sigaction(SIGINT, &sa_stop, NULL);
    sigaction(SIGTERM, &sa_stop, NULL);

    struct sigaction sa_hup;
    memset(&sa_hup, 0, sizeof(sa_hup));
    sa_hup.sa_handler = on_reload_signal;
    sigaction(SIGHUP, &sa_hup, NULL);

    signal(SIGPIPE, SIG_IGN);

    char dev_path[PATH_MAX] = {0};
    int src_fd = evdev_find_touchpad(cfg.device_vendor, cfg.device_product,
                                     cfg.device_substr, dev_path, sizeof(dev_path));
    if (src_fd < 0) {
        fprintf(stderr,
                "touchpad-edges: cannot open touchpad (vendor=0x%04x product=0x%04x substr='%s')\n",
                cfg.device_vendor, cfg.device_product, cfg.device_substr);
        return 1;
    }

    if (test_mode) {
        int rc = run_hardware_test(src_fd, dev_path, &cfg);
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

    if (cfg.enable_audio)      (void)audio_init();
    if (cfg.enable_brightness) (void)bright_init(cfg.backlight_dev);
    if (cfg.enable_media)      (void)media_init(cfg.seek_range_sec);
    osd_init(cfg.enable_osd);

    usleep(100000);

    if (ioctl(src_fd, EVIOCGRAB, 1) < 0) {
        perror("EVIOCGRAB");
        (void)ioctl(ufd, UI_DEV_DESTROY);
        close(ufd);
        close(src_fd);
        media_shutdown();
        bright_shutdown();
        audio_shutdown();
        return 1;
    }

    struct tp_state st;
    struct tp_callbacks cb = {
        .forward        = cb_forward,
        .set_volume     = cb_set_volume,
        .set_brightness = cb_set_brightness,
        .can_seek_media = cb_can_seek_media,
        .seek_media     = cb_seek_media,
        .toggle_mute    = cb_toggle_mute,
        .play_pause     = cb_play_pause,
        .ctx            = &ufd,
    };
    tp_state_init(&st, abs_x.minimum, abs_x.maximum, abs_y.minimum, abs_y.maximum, &cfg, cb, debug);

    fprintf(stderr,
            "touchpad-edges: active on %s (cfg:%s | L:%s R:%s T:%s TL:%s TR:%s OSD:%s)\n",
            dev_path, cfg_loaded ? cfg_path : "defaults",
            cfg.enable_left_edge  ? tp_edge_action_name(cfg.left_edge_action)   : "off",
            cfg.enable_right_edge ? tp_edge_action_name(cfg.right_edge_action)  : "off",
            cfg.enable_top_edge   ? tp_top_edge_action_name(cfg.top_edge_action) : "off",
            cfg.enable_top_left   ? tp_corner_action_name(cfg.top_left_action)  : "off",
            cfg.enable_top_right  ? tp_corner_action_name(cfg.top_right_action) : "off",
            cfg.enable_osd ? "on" : "off");

    struct input_event evbuf[32];

    while (!g_stop) {
        /* Apply SIGHUP hot-reload safely once no finger is actively mid-gesture */
        if (g_reload && st.mode == TP_MODE_IDLE) {
            g_reload = 0;
            struct tp_config new_cfg;
            bool reloaded = tp_config_load_file(&new_cfg, cfg_path);
            tp_state_apply_config(&st, &new_cfg);
            media_set_seek_range(new_cfg.seek_range_sec);
            osd_set_enabled(new_cfg.enable_osd);
            fprintf(stderr,
                    "touchpad-edges: reloaded %s (L:%s R:%s T:%s TL:%s TR:%s OSD:%s)\n",
                    reloaded ? cfg_path : "defaults",
                    new_cfg.enable_left_edge  ? tp_edge_action_name(new_cfg.left_edge_action)   : "off",
                    new_cfg.enable_right_edge ? tp_edge_action_name(new_cfg.right_edge_action)  : "off",
                    new_cfg.enable_top_edge   ? tp_top_edge_action_name(new_cfg.top_edge_action) : "off",
                    new_cfg.enable_top_left   ? tp_corner_action_name(new_cfg.top_left_action)  : "off",
                    new_cfg.enable_top_right  ? tp_corner_action_name(new_cfg.top_right_action) : "off",
                    new_cfg.enable_osd ? "on" : "off");
        }

        struct pollfd pfds[3];
        nfds_t nfds = 1;
        pfds[0].fd = src_fd;
        pfds[0].events = POLLIN;
        pfds[0].revents = 0;

        int bright_idx = -1;
        short bev = 0;
        int bfd = bright_poll_fd(&bev);
        if (bfd >= 0) {
            bright_idx = (int)nfds;
            pfds[nfds].fd = bfd;
            pfds[nfds].events = bev;
            pfds[nfds].revents = 0;
            nfds++;
        }

        int media_idx = -1;
        short mev = 0;
        int mfd = media_poll_fd(&mev);
        if (mfd >= 0) {
            media_idx = (int)nfds;
            pfds[nfds].fd = mfd;
            pfds[nfds].events = mev;
            pfds[nfds].revents = 0;
            nfds++;
        }

        int timeout_ms = -1;
        if (st.pending_dirty) {
            timeout_ms = st.cfg.update_min_ms;
            if (st.pending_is_seek && timeout_ms < 50) {
                timeout_ms = 50;
            }
        }
        int media_tmo = media_poll_timeout_ms(now_ms());
        if (media_tmo >= 0 && (timeout_ms < 0 || media_tmo < timeout_ms)) {
            timeout_ms = media_tmo;
        }
        int pr = poll(pfds, nfds, timeout_ms);
        if (pr < 0) {
            if (errno == EINTR) continue;
            break;
        }

        if (pr > 0 && (pfds[0].revents & POLLIN)) {
            int64_t t_ms = now_ms();
            media_maybe_reconnect(t_ms);
            for (;;) {
                if (g_stop) break;
                ssize_t n = read(src_fd, evbuf, sizeof(evbuf));
                if (n > 0) {
                    size_t cnt = (size_t)n / sizeof(struct input_event);
                    for (size_t i = 0; i < cnt && !g_stop; i++) {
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

        if (g_stop) break;

        if (pr > 0 && (pfds[0].revents & (POLLERR | POLLHUP | POLLNVAL))) {
            break;
        }

        if (bright_idx >= 0 && pfds[bright_idx].revents != 0) {
            bright_on_poll(pfds[bright_idx].revents);
        }
        if (media_idx >= 0 && (pfds[media_idx].revents != 0 || (pr == 0 && media_tmo >= 0))) {
            media_on_poll(pfds[media_idx].revents, now_ms());
        }

        if (st.pending_dirty) {
            tp_flush_slider(&st, now_ms(), false);
        }
    }

    (void)ioctl(src_fd, EVIOCGRAB, 0);
    (void)ioctl(ufd, UI_DEV_DESTROY);
    close(ufd);
    close(src_fd);
    media_shutdown();
    bright_shutdown();
    audio_shutdown();

    if (g_uinput_failed) {
        fprintf(stderr, "touchpad-edges: released physical touchpad grab after virtual device write failure\n");
        return 1;
    }

    return 0;
}
