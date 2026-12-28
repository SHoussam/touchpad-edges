#define _GNU_SOURCE
#include "brightness.h"
#include "config.h"
#include "osd.h"

#include <dirent.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <systemd/sd-bus.h>

struct bright_ctrl {
    bool enabled;
    sd_bus *bus;
    uint32_t max_val;
    int64_t last_reconnect_ms;
    char dev_name[64];
};

static struct bright_ctrl g_bright = {
    .enabled = false,
    .bus = NULL,
    .max_val = 19200,
    .last_reconnect_ms = -TP_BUS_RECONNECT_MS,
    .dev_name = TP_BACKLIGHT_DEV,
};

static void drop_bus(void) {
    if (g_bright.bus) {
        sd_bus_unref(g_bright.bus);
        g_bright.bus = NULL;
    }
}

static void detect_backlight_device(char *out, size_t out_sz) {
    out[0] = '\0';
    DIR *dir = opendir("/sys/class/backlight");
    if (!dir) return;

    struct dirent *ent;
    int best_rank = -1;
    while ((ent = readdir(dir)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        size_t len = strlen(ent->d_name);
        if (len >= out_sz) continue;

        /* Prefer native GPU/panel backlights over generic ACPI fallbacks */
        int rank = 1;
        if (strncmp(ent->d_name, "intel_backlight", 15) == 0 ||
            strncmp(ent->d_name, "amdgpu_bl", 9) == 0 ||
            strncmp(ent->d_name, "apple", 5) == 0) {
            rank = 3;
        } else if (strncmp(ent->d_name, "nvidia", 6) == 0 ||
                   strncmp(ent->d_name, "radeon", 6) == 0) {
            rank = 2;
        }

        if (rank > best_rank) {
            best_rank = rank;
            memcpy(out, ent->d_name, len + 1);
        }
    }
    closedir(dir);
}

bool bright_init(const char *backlight_dev) {
    g_bright.enabled = true;
    if (backlight_dev && backlight_dev[0] && strcasecmp(backlight_dev, "auto") != 0) {
        snprintf(g_bright.dev_name, sizeof(g_bright.dev_name), "%s", backlight_dev);
    } else {
        detect_backlight_device(g_bright.dev_name, sizeof(g_bright.dev_name));
        if (!g_bright.dev_name[0]) {
            snprintf(g_bright.dev_name, sizeof(g_bright.dev_name), "intel_backlight");
        }
    }

    char sys_path[128];
    int n = snprintf(sys_path, sizeof(sys_path), "/sys/class/backlight/%s/max_brightness",
                     g_bright.dev_name);
    if (n > 0 && (size_t)n < sizeof(sys_path)) {
        FILE *f = fopen(sys_path, "r");
        if (f) {
            unsigned long v = 0;
            if (fscanf(f, "%lu", &v) == 1 && v > 0 && v <= UINT32_MAX) {
                g_bright.max_val = (uint32_t)v;
            }
            fclose(f);
        }
    }
    if (sd_bus_open_system(&g_bright.bus) < 0) {
        g_bright.bus = NULL;
        return false;
    }
    return true;
}

void bright_shutdown(void) {
    g_bright.enabled = false;
    drop_bus();
}

int bright_poll_fd(short *events_out) {
    if (!g_bright.bus) return -1;
    int fd = sd_bus_get_fd(g_bright.bus);
    if (fd < 0) {
        drop_bus();
        return -1;
    }
    int ev = sd_bus_get_events(g_bright.bus);
    if (ev < 0) {
        drop_bus();
        return -1;
    }
    if (events_out) *events_out = (short)ev;
    return fd;
}

void bright_on_poll(short revents) {
    if (!g_bright.bus) return;
    if (revents & (POLLERR | POLLHUP | POLLNVAL)) {
        drop_bus();
        return;
    }
    for (;;) {
        int r = sd_bus_process(g_bright.bus, NULL);
        if (r < 0) {
            drop_bus();
            return;
        }
        if (r == 0) break;
    }
}

void bright_set_percent(int pct, int64_t now_ms) {
    if (!g_bright.enabled) return;
    if (pct < 1) pct = 1;
    if (pct > 100) pct = 100;

    if (!g_bright.bus && (now_ms - g_bright.last_reconnect_ms) >= TP_BUS_RECONNECT_MS) {
        g_bright.last_reconnect_ms = now_ms;
        if (sd_bus_open_system(&g_bright.bus) < 0) {
            g_bright.bus = NULL;
        }
    }

    if (g_bright.bus) {
        uint32_t raw = (uint32_t)(((uint64_t)pct * (uint64_t)g_bright.max_val + 50ULL) / 100ULL);
        if (raw < 1) raw = 1;
        if (raw > g_bright.max_val) raw = g_bright.max_val;

        /* NO_REPLY_EXPECTED: logind sends no reply packet -> zero reply-queue allocation */
        sd_bus_message *m = NULL;
        int r = sd_bus_message_new_method_call(
            g_bright.bus, &m,
            "org.freedesktop.login1",
            "/org/freedesktop/login1/session/auto",
            "org.freedesktop.login1.Session",
            "SetBrightness");
        if (r >= 0) {
            r = sd_bus_message_set_expect_reply(m, 0);
        }
        if (r >= 0) {
            r = sd_bus_message_append(m, "ssu", "backlight", g_bright.dev_name, raw);
        }
        if (r >= 0) {
            r = sd_bus_send(g_bright.bus, m, NULL);
        }
        sd_bus_message_unref(m);

        if (r < 0) {
            drop_bus();
        } else {
            /* Drive non-blocking write queue once; poll() finishes any remainder */
            int pr = sd_bus_process(g_bright.bus, NULL);
            if (pr < 0) drop_bus();
        }
    }

    osd_show("brightness", pct, now_ms);
}
