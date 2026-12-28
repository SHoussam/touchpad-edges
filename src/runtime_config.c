#define _GNU_SOURCE
#include "runtime_config.h"
#include "config.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

void tp_config_defaults(struct tp_config *cfg) {
    memset(cfg, 0, sizeof(*cfg));

    cfg->enable_right_edge = true;
    cfg->enable_left_edge  = true;
    cfg->enable_top_edge   = true;
    cfg->enable_top_left   = true;
    cfg->enable_top_right  = true;
    cfg->enable_osd        = true;
    cfg->enable_audio      = true;
    cfg->enable_brightness = true;
    cfg->enable_media      = true;

    cfg->right_edge_action = TP_EDGE_VOLUME;
    cfg->left_edge_action  = TP_EDGE_BRIGHTNESS;
    cfg->top_edge_action   = TP_TOP_EDGE_SEEK;
    cfg->top_left_action   = TP_CORNER_PLAY_PAUSE;
    cfg->top_right_action  = TP_CORNER_MUTE;

    cfg->brightness_min_pct     = 1;
    cfg->volume_max_pct         = 100;
    cfg->unmute_on_volume_slide = true;
    cfg->seek_range_sec         = TP_SEEK_RANGE_SEC;

    cfg->side_edge_frac   = TP_SIDE_EDGE_FRAC;
    cfg->top_edge_frac    = TP_TOP_EDGE_FRAC;
    cfg->corner_x_frac    = TP_CORNER_X_FRAC;
    cfg->corner_y_frac    = TP_CORNER_Y_FRAC;
    cfg->rail_margin_frac = TP_RAIL_MARGIN_FRAC;

    cfg->slide_start_y  = TP_SLIDE_START_Y;
    cfg->inward_escape  = TP_INWARD_ESCAPE;
    cfg->tap_max_move   = TP_TAP_MAX_MOVE;
    cfg->tap_max_ms     = TP_TAP_MAX_MS;
    cfg->pending_max_ms = TP_PENDING_MAX_MS;

    cfg->ema_alpha     = TP_EMA_ALPHA;
    cfg->update_min_ms = TP_UPDATE_MIN_MS;

    cfg->device_vendor  = TP_TARGET_VENDOR;
    cfg->device_product = TP_TARGET_PRODUCT;
    snprintf(cfg->device_substr, sizeof(cfg->device_substr), "%s", TP_TARGET_SUBSTR);
    snprintf(cfg->backlight_dev, sizeof(cfg->backlight_dev), "%s", TP_BACKLIGHT_DEV);
}

bool tp_config_default_path(char *out, size_t out_sz) {
    const char *xdg = getenv("XDG_CONFIG_HOME");
    if (xdg && xdg[0]) {
        int n = snprintf(out, out_sz, "%s/touchpad-edges/config.conf", xdg);
        return (n > 0 && (size_t)n < out_sz);
    }
    const char *home = getenv("HOME");
    if (home && home[0]) {
        int n = snprintf(out, out_sz, "%s/.config/touchpad-edges/config.conf", home);
        return (n > 0 && (size_t)n < out_sz);
    }
    return false;
}

static char *trim_inplace(char *s) {
    while (*s && isspace((unsigned char)*s)) s++;
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) {
        s[--len] = '\0';
    }
    return s;
}

static bool parse_bool(const char *val, bool *out) {
    if (strcasecmp(val, "true") == 0 || strcasecmp(val, "yes") == 0 ||
        strcasecmp(val, "on") == 0   || strcmp(val, "1") == 0) {
        *out = true;
        return true;
    }
    if (strcasecmp(val, "false") == 0 || strcasecmp(val, "no") == 0 ||
        strcasecmp(val, "off") == 0   || strcmp(val, "0") == 0) {
        *out = false;
        return true;
    }
    return false;
}

static bool parse_int_range(const char *val, int min_v, int max_v, int *out) {
    errno = 0;
    char *end = NULL;
    long v = strtol(val, &end, 0);
    if (errno != 0 || end == val || *end != '\0') return false;
    if (v < (long)min_v || v > (long)max_v) return false;
    *out = (int)v;
    return true;
}

static bool parse_u16_hex(const char *val, uint16_t *out) {
    if (strcasecmp(val, "auto") == 0) {
        *out = 0;
        return true;
    }
    errno = 0;
    char *end = NULL;
    unsigned long v = strtoul(val, &end, 0);
    if (errno != 0 || end == val || *end != '\0' || v > 0xFFFFUL) return false;
    *out = (uint16_t)v;
    return true;
}

static bool parse_double_range(const char *val, double min_v, double max_v, double *out) {
    errno = 0;
    char *end = NULL;
    double v = strtod(val, &end);
    if (errno != 0 || end == val || *end != '\0') return false;
    if (v < min_v || v > max_v) return false;
    *out = v;
    return true;
}

static bool parse_edge_action(const char *val, enum tp_edge_action *out) {
    if (strcasecmp(val, "none") == 0 || strcasecmp(val, "off") == 0 || strcasecmp(val, "disabled") == 0) {
        *out = TP_EDGE_NONE;
        return true;
    }
    if (strcasecmp(val, "volume") == 0) {
        *out = TP_EDGE_VOLUME;
        return true;
    }
    if (strcasecmp(val, "brightness") == 0) {
        *out = TP_EDGE_BRIGHTNESS;
        return true;
    }
    return false;
}

static bool parse_corner_action(const char *val, enum tp_corner_action *out) {
    if (strcasecmp(val, "none") == 0 || strcasecmp(val, "off") == 0 || strcasecmp(val, "disabled") == 0) {
        *out = TP_CORNER_NONE;
        return true;
    }
    if (strcasecmp(val, "play_pause") == 0 || strcasecmp(val, "playpause") == 0) {
        *out = TP_CORNER_PLAY_PAUSE;
        return true;
    }
    if (strcasecmp(val, "mute") == 0) {
        *out = TP_CORNER_MUTE;
        return true;
    }
    return false;
}

static bool parse_top_edge_action(const char *val, enum tp_top_edge_action *out) {
    if (strcasecmp(val, "none") == 0 || strcasecmp(val, "off") == 0 || strcasecmp(val, "disabled") == 0) {
        *out = TP_TOP_EDGE_NONE;
        return true;
    }
    if (strcasecmp(val, "seek") == 0 || strcasecmp(val, "media_seek") == 0) {
        *out = TP_TOP_EDGE_SEEK;
        return true;
    }
    return false;
}

static void apply_kv(struct tp_config *cfg, const char *path, int lineno,
                     const char *key, const char *val) {
    bool ok = false;

    if (strcmp(key, "enable_right_edge") == 0) {
        ok = parse_bool(val, &cfg->enable_right_edge);
    } else if (strcmp(key, "enable_left_edge") == 0) {
        ok = parse_bool(val, &cfg->enable_left_edge);
    } else if (strcmp(key, "enable_top_edge") == 0) {
        ok = parse_bool(val, &cfg->enable_top_edge);
    } else if (strcmp(key, "enable_top_left") == 0) {
        ok = parse_bool(val, &cfg->enable_top_left);
    } else if (strcmp(key, "enable_top_right") == 0) {
        ok = parse_bool(val, &cfg->enable_top_right);
    } else if (strcmp(key, "enable_osd") == 0) {
        ok = parse_bool(val, &cfg->enable_osd);
    } else if (strcmp(key, "enable_audio") == 0) {
        ok = parse_bool(val, &cfg->enable_audio);
    } else if (strcmp(key, "enable_brightness") == 0) {
        ok = parse_bool(val, &cfg->enable_brightness);
    } else if (strcmp(key, "enable_media") == 0) {
        ok = parse_bool(val, &cfg->enable_media);
    } else if (strcmp(key, "right_edge_action") == 0) {
        ok = parse_edge_action(val, &cfg->right_edge_action);
    } else if (strcmp(key, "left_edge_action") == 0) {
        ok = parse_edge_action(val, &cfg->left_edge_action);
    } else if (strcmp(key, "top_edge_action") == 0) {
        ok = parse_top_edge_action(val, &cfg->top_edge_action);
    } else if (strcmp(key, "top_left_action") == 0) {
        ok = parse_corner_action(val, &cfg->top_left_action);
    } else if (strcmp(key, "top_right_action") == 0) {
        ok = parse_corner_action(val, &cfg->top_right_action);
    } else if (strcmp(key, "brightness_min_percent") == 0) {
        ok = parse_int_range(val, 1, 50, &cfg->brightness_min_pct);
    } else if (strcmp(key, "volume_max_percent") == 0) {
        ok = parse_int_range(val, 10, 150, &cfg->volume_max_pct);
    } else if (strcmp(key, "unmute_on_volume_slide") == 0) {
        ok = parse_bool(val, &cfg->unmute_on_volume_slide);
    } else if (strcmp(key, "media_seek_seconds") == 0) {
        ok = parse_int_range(val, 10, 600, &cfg->seek_range_sec);
    } else if (strcmp(key, "side_edge_width") == 0) {
        ok = parse_double_range(val, 0.02, 0.35, &cfg->side_edge_frac);
    } else if (strcmp(key, "top_edge_height") == 0) {
        ok = parse_double_range(val, 0.05, 0.35, &cfg->top_edge_frac);
    } else if (strcmp(key, "corner_width") == 0) {
        ok = parse_double_range(val, 0.05, 0.35, &cfg->corner_x_frac);
    } else if (strcmp(key, "corner_height") == 0) {
        ok = parse_double_range(val, 0.05, 0.45, &cfg->corner_y_frac);
    } else if (strcmp(key, "rail_margin") == 0) {
        ok = parse_double_range(val, 0.00, 0.25, &cfg->rail_margin_frac);
    } else if (strcmp(key, "slide_start_threshold") == 0) {
        ok = parse_int_range(val, 10, 400, &cfg->slide_start_y);
    } else if (strcmp(key, "inward_escape_threshold") == 0) {
        ok = parse_int_range(val, 20, 600, &cfg->inward_escape);
    } else if (strcmp(key, "tap_max_move") == 0) {
        ok = parse_int_range(val, 20, 500, &cfg->tap_max_move);
    } else if (strcmp(key, "tap_max_ms") == 0) {
        ok = parse_int_range(val, 50, 1000, &cfg->tap_max_ms);
    } else if (strcmp(key, "pending_max_ms") == 0) {
        ok = parse_int_range(val, 100, 2000, &cfg->pending_max_ms);
    } else if (strcmp(key, "smoothing_alpha") == 0) {
        ok = parse_double_range(val, 0.05, 1.00, &cfg->ema_alpha);
    } else if (strcmp(key, "update_interval_ms") == 0) {
        ok = parse_int_range(val, 5, 200, &cfg->update_min_ms);
    } else if (strcmp(key, "device_vendor") == 0) {
        ok = parse_u16_hex(val, &cfg->device_vendor);
    } else if (strcmp(key, "device_product") == 0) {
        ok = parse_u16_hex(val, &cfg->device_product);
    } else if (strcmp(key, "device_name_substr") == 0) {
        if (strcasecmp(val, "auto") == 0 || val[0] == '\0') {
            cfg->device_substr[0] = '\0';
            ok = true;
        } else if (strlen(val) < sizeof(cfg->device_substr)) {
            snprintf(cfg->device_substr, sizeof(cfg->device_substr), "%s", val);
            ok = true;
        }
    } else if (strcmp(key, "backlight_device") == 0) {
        if (val[0] != '\0' && strlen(val) < sizeof(cfg->backlight_dev) && strchr(val, '/') == NULL) {
            snprintf(cfg->backlight_dev, sizeof(cfg->backlight_dev), "%s", val);
            ok = true;
        }
    } else {
        fprintf(stderr, "touchpad-edges: %s:%d: unknown key '%s' (ignored)\n", path, lineno, key);
        return;
    }

    if (!ok) {
        fprintf(stderr, "touchpad-edges: %s:%d: invalid value '%s' for '%s' (keeping default)\n",
                path, lineno, val, key);
    }
}

bool tp_config_load_file(struct tp_config *cfg, const char *path) {
    tp_config_defaults(cfg);
    if (!path || !path[0]) return false;

    FILE *f = fopen(path, "r");
    if (!f) return false;

    char line[512];
    int lineno = 0;
    while (fgets(line, sizeof(line), f) != NULL) {
        lineno++;

        /* Strip comments starting with '#' or ';' */
        char *comment = strpbrk(line, "#;");
        if (comment) *comment = '\0';

        char *s = trim_inplace(line);
        if (s[0] == '\0') continue;

        /* Skip optional [section] headers so INI-style grouping is supported */
        if (s[0] == '[') continue;

        char *eq = strchr(s, '=');
        if (!eq) {
            fprintf(stderr, "touchpad-edges: %s:%d: expected 'key = value'\n", path, lineno);
            continue;
        }
        *eq = '\0';
        char *key = trim_inplace(s);
        char *val = trim_inplace(eq + 1);

        /* Strip optional matching quotes around string values */
        size_t vlen = strlen(val);
        if (vlen >= 2 && ((val[0] == '"' && val[vlen - 1] == '"') ||
                          (val[0] == '\'' && val[vlen - 1] == '\''))) {
            val[vlen - 1] = '\0';
            val++;
        }

        apply_kv(cfg, path, lineno, key, val);
    }

    fclose(f);
    return true;
}

const char *tp_edge_action_name(enum tp_edge_action a) {
    switch (a) {
    case TP_EDGE_VOLUME:     return "volume";
    case TP_EDGE_BRIGHTNESS: return "brightness";
    default:                 return "none";
    }
}

const char *tp_corner_action_name(enum tp_corner_action a) {
    switch (a) {
    case TP_CORNER_PLAY_PAUSE: return "play_pause";
    case TP_CORNER_MUTE:       return "mute";
    default:                   return "none";
    }
}

const char *tp_top_edge_action_name(enum tp_top_edge_action a) {
    switch (a) {
    case TP_TOP_EDGE_SEEK: return "seek";
    default:               return "none";
    }
}

void tp_config_print(const struct tp_config *cfg, const char *source_path) {
    printf("# Active touchpad-edges configuration (source: %s)\n",
           (source_path && source_path[0]) ? source_path : "built-in defaults");
    printf("[modules]\n");
    printf("enable_right_edge = %s\n", cfg->enable_right_edge ? "true" : "false");
    printf("enable_left_edge  = %s\n", cfg->enable_left_edge  ? "true" : "false");
    printf("enable_top_edge   = %s\n", cfg->enable_top_edge   ? "true" : "false");
    printf("enable_top_left   = %s\n", cfg->enable_top_left   ? "true" : "false");
    printf("enable_top_right  = %s\n", cfg->enable_top_right  ? "true" : "false");
    printf("enable_osd        = %s\n", cfg->enable_osd        ? "true" : "false");
    printf("enable_audio      = %s\n", cfg->enable_audio      ? "true" : "false");
    printf("enable_brightness = %s\n", cfg->enable_brightness ? "true" : "false");
    printf("enable_media      = %s\n", cfg->enable_media      ? "true" : "false");
    printf("\n[actions]\n");
    printf("right_edge_action      = %s\n", tp_edge_action_name(cfg->right_edge_action));
    printf("left_edge_action       = %s\n", tp_edge_action_name(cfg->left_edge_action));
    printf("top_edge_action        = %s\n", tp_top_edge_action_name(cfg->top_edge_action));
    printf("top_left_action        = %s\n", tp_corner_action_name(cfg->top_left_action));
    printf("top_right_action       = %s\n", tp_corner_action_name(cfg->top_right_action));
    printf("brightness_min_percent = %d\n", cfg->brightness_min_pct);
    printf("volume_max_percent     = %d\n", cfg->volume_max_pct);
    printf("unmute_on_volume_slide = %s\n", cfg->unmute_on_volume_slide ? "true" : "false");
    printf("media_seek_seconds     = %d\n", cfg->seek_range_sec);
    printf("\n[geometry]\n");
    printf("side_edge_width = %.3f\n", cfg->side_edge_frac);
    printf("top_edge_height = %.3f\n", cfg->top_edge_frac);
    printf("corner_width    = %.3f\n", cfg->corner_x_frac);
    printf("corner_height   = %.3f\n", cfg->corner_y_frac);
    printf("rail_margin     = %.3f\n", cfg->rail_margin_frac);
    printf("\n[feel]\n");
    printf("slide_start_threshold   = %d\n", cfg->slide_start_y);
    printf("inward_escape_threshold = %d\n", cfg->inward_escape);
    printf("tap_max_move            = %d\n", cfg->tap_max_move);
    printf("tap_max_ms              = %d\n", cfg->tap_max_ms);
    printf("pending_max_ms          = %d\n", cfg->pending_max_ms);
    printf("smoothing_alpha         = %.2f\n", cfg->ema_alpha);
    printf("update_interval_ms      = %d\n", cfg->update_min_ms);
    printf("\n[hardware]\n");
    if (cfg->device_vendor == 0) printf("device_vendor      = auto\n");
    else                         printf("device_vendor      = 0x%04x\n", cfg->device_vendor);
    if (cfg->device_product == 0) printf("device_product     = auto\n");
    else                          printf("device_product     = 0x%04x\n", cfg->device_product);
    printf("device_name_substr = %s\n", cfg->device_substr[0] ? cfg->device_substr : "auto");
    printf("backlight_device   = %s\n", cfg->backlight_dev);
}
