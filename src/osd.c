#define _GNU_SOURCE
#include "osd.h"
#include "config.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

static char g_sock_path[sizeof(((struct sockaddr_un *)0)->sun_path)] = {0};
static int64_t g_last_scan_ms = -TP_SOCK_RESCAN_MS;
static bool g_osd_enabled = true;

static bool scan_socket(int64_t now_ms) {
    if ((now_ms - g_last_scan_ms) < TP_SOCK_RESCAN_MS) {
        return g_sock_path[0] != '\0';
    }
    g_last_scan_ms = now_ms;

    const char *rt = getenv("XDG_RUNTIME_DIR");
    char rt_fallback[64];
    if (!rt || !rt[0]) {
        snprintf(rt_fallback, sizeof(rt_fallback), "/run/user/%u", (unsigned)getuid());
        rt = rt_fallback;
    }

    DIR *dir = opendir(rt);
    if (!dir) return false;

    bool found = false;
    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL) {
        if (strncmp(ent->d_name, "omarchy-shell-", 14) != 0) continue;
        size_t l = strlen(ent->d_name);
        if (l < 19 || strcmp(ent->d_name + l - 5, ".sock") != 0) continue;

        char cand[sizeof(g_sock_path)];
        int n = snprintf(cand, sizeof(cand), "%s/%s", rt, ent->d_name);
        if (n <= 0 || (size_t)n >= sizeof(cand)) continue;

        struct stat st;
        if (stat(cand, &st) == 0 && S_ISSOCK(st.st_mode)) {
            memcpy(g_sock_path, cand, (size_t)n + 1);
            found = true;
            break;
        }
    }
    closedir(dir);
    return found;
}

static bool send_once(const char *msg, size_t len) {
    if (!g_sock_path[0]) return false;

    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return false;

    struct timeval tv = { .tv_sec = 0, .tv_usec = TP_OSD_TIMEOUT_US };
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    memcpy(addr.sun_path, g_sock_path, sizeof(addr.sun_path));

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(fd);
        return false;
    }

    bool ok = false;
    ssize_t wn = send(fd, msg, len, MSG_NOSIGNAL);
    if (wn == (ssize_t)len) {
        char rep[32];
        ssize_t rn = recv(fd, rep, sizeof(rep), 0);
        if (rn > 0 && strncmp(rep, "OK", 2) == 0) {
            ok = true;
        }
    }
    close(fd);
    return ok;
}

static void send_ipc(const char *msg, size_t len, int64_t now_ms) {
    if (!g_sock_path[0] && !scan_socket(now_ms)) return;
    if (!send_once(msg, len)) {
        g_sock_path[0] = '\0';
        if (scan_socket(now_ms)) {
            (void)send_once(msg, len);
        }
    }
}

void osd_init(bool enabled) {
    g_osd_enabled = enabled;
    g_last_scan_ms = -TP_SOCK_RESCAN_MS;
    (void)scan_socket(0);
}

void osd_set_enabled(bool enabled) {
    g_osd_enabled = enabled;
}

const char *osd_socket_path(void) {
    return g_sock_path[0] ? g_sock_path : "pending";
}

void osd_show_text(const char *icon, int pct, const char *text, int64_t now_ms) {
    if (!g_osd_enabled) return;
    if (pct < 0) pct = 0;
    if (pct > 150) pct = 150;
    char buf[256];
    int n = snprintf(buf, sizeof(buf),
        "osd\x1fshow\x1f{\"icon\":\"%s\",\"message\":\"\",\"value\":\"%d\","
        "\"progressText\":\"%s\",\"max\":\"100\",\"duration\":\"850\"}\x1e",
        icon, pct, (text && text[0]) ? text : "");
    if (n > 0 && (size_t)n < sizeof(buf)) {
        send_ipc(buf, (size_t)n, now_ms);
    }
}

void osd_show(const char *icon, int pct, int64_t now_ms) {
    char txt[16];
    snprintf(txt, sizeof(txt), "%d%%", pct);
    osd_show_text(icon, pct, txt, now_ms);
}

void osd_media_play_pause(int64_t now_ms) {
    static const char msg[] = "media\x1fplayPause\x1e";
    send_ipc(msg, sizeof(msg) - 1, now_ms);
}
